#include "core/delta.h"

#include <windows.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "core/fileio.h"
#include "core/sha256.h"

// zstddeclib.c is compiled as C and defines these symbols with C linkage. Only the subset used
// here is declared; the layouts of the two stream structs are the stable public ABI.
extern "C" {
struct ZSTD_DCtx_s;
typedef struct ZSTD_DCtx_s ZSTD_DCtx;
typedef struct {
    const void* src;
    size_t size;
    size_t pos;
} ZSTD_inBuffer;
typedef struct {
    void* dst;
    size_t size;
    size_t pos;
} ZSTD_outBuffer;

ZSTD_DCtx* ZSTD_createDCtx(void);
size_t ZSTD_freeDCtx(ZSTD_DCtx* dctx);
size_t ZSTD_DCtx_setParameter(ZSTD_DCtx* dctx, int param, int value);
size_t ZSTD_DCtx_refPrefix_advanced(ZSTD_DCtx* dctx, const void* prefix, size_t prefixSize, int dictContentType);
size_t ZSTD_decompressStream(ZSTD_DCtx* zds, ZSTD_outBuffer* output, ZSTD_inBuffer* input);
unsigned ZSTD_isError(size_t code);
const char* ZSTD_getErrorName(size_t code);
}

namespace blueward {

namespace {

// zstd.h: ZSTD_d_windowLogMax = 100; ZSTD_dictContentType_e: rawContent = 1.
constexpr int kZstdDWindowLogMax = 100;
constexpr int kZstdDictRawContent = 1;
constexpr std::size_t kOutChunk = 1u << 20;

bool WriteAll(HANDLE file, const void* data, std::size_t size) {
    const char* bytes = static_cast<const char*>(data);
    while (size > 0) {
        DWORD written = 0;
        const DWORD chunk = static_cast<DWORD>(size > 0x40000000u ? 0x40000000u : size);
        if (!WriteFile(file, bytes, chunk, &written, nullptr) || written == 0) return false;
        bytes += written;
        size -= written;
    }
    return true;
}

}  // namespace

bool ApplyZstdPatch(const std::wstring& basePath, const std::wstring& deltaPath, const std::wstring& outputPath,
                    const std::string& baseSha256, std::uint64_t expectedSize, const std::string& expectedSha256,
                    std::string& error, std::string* code) {
    error.clear();
    if (code) code->clear();
    auto fail = [&](const char* errorCode, std::string message) {
        if (code) *code = errorCode;
        error = std::move(message);
        return false;
    };
    if (!IsSha256Hex(baseSha256) || !IsSha256Hex(expectedSha256) || expectedSize == 0)
        return fail("E_DELTA_APPLY", "the delta request is incomplete");

    std::string base;
    if (!ReadFileBytes(basePath, base, kDeltaBaseLimit) || base.empty())
        return fail("E_DELTA_BASE", "cannot read the base file (missing, empty or larger than 512 MiB)");
    std::string baseHash;
    if (!Sha256Bytes(base.data(), base.size(), baseHash) || baseHash != baseSha256)
        return fail("E_DELTA_BASE", "the base file does not match before_sha256");

    std::string delta;
    if (!ReadFileBytes(deltaPath, delta, kDeltaBlobLimit) || delta.empty())
        return fail("E_DELTA_APPLY", "cannot read the delta blob (missing, empty or larger than 512 MiB)");

    ZSTD_DCtx* dctx = ZSTD_createDCtx();
    if (!dctx) return fail("E_DELTA_APPLY", "cannot create the zstd decoder");
    size_t setup = ZSTD_DCtx_setParameter(dctx, kZstdDWindowLogMax, kDeltaWindowLog);
    if (!ZSTD_isError(setup)) setup = ZSTD_DCtx_refPrefix_advanced(dctx, base.data(), base.size(), kZstdDictRawContent);
    if (ZSTD_isError(setup)) {
        const std::string why = ZSTD_getErrorName(setup);
        ZSTD_freeDCtx(dctx);
        return fail("E_DELTA_APPLY", "the zstd decoder refused the base: " + why);
    }

    HANDLE out = CreateFileW(outputPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) {
        ZSTD_freeDCtx(dctx);
        return fail("E_DELTA_OUTPUT", "cannot create the patched file (Windows " + std::to_string(GetLastError()) + ")");
    }

    ZSTD_inBuffer input{delta.data(), delta.size(), 0};
    std::vector<char> buffer(kOutChunk);
    std::uint64_t total = 0;
    bool complete = false;
    bool ok = true;
    std::string failureCode = "E_DELTA_APPLY";
    std::string failureText;
    while (ok && !complete) {
        const size_t consumed = input.pos;
        ZSTD_outBuffer output{buffer.data(), buffer.size(), 0};
        const size_t result = ZSTD_decompressStream(dctx, &output, &input);
        if (ZSTD_isError(result)) {
            ok = false;
            failureText = std::string("the zstd frame is invalid: ") + ZSTD_getErrorName(result);
            break;
        }
        if (result != 0 && input.pos == consumed && output.pos == 0) {
            ok = false;
            failureText = "the zstd decoder made no progress";
            break;
        }
        if (output.pos > 0) {
            if (total + output.pos > expectedSize) {
                ok = false;
                failureCode = "E_DELTA_OUTPUT";
                failureText = "the patched file is larger than the manifest size";
                break;
            }
            if (!WriteAll(out, buffer.data(), output.pos)) {
                ok = false;
                failureCode = "E_DELTA_OUTPUT";
                failureText = "cannot write the patched file (Windows " + std::to_string(GetLastError()) + ")";
                break;
            }
            total += output.pos;
        }
        if (result == 0) {
            complete = true;
            if (input.pos != input.size) {
                ok = false;
                failureText = "the delta blob has trailing bytes after the frame";
            }
        } else if (input.pos == input.size && output.pos == 0) {
            ok = false;
            failureText = "the delta blob ends before the frame is complete";
        }
    }
    if (ok && !FlushFileBuffers(out)) {
        ok = false;
        failureCode = "E_DELTA_OUTPUT";
        failureText = "cannot flush the patched file (Windows " + std::to_string(GetLastError()) + ")";
    }
    CloseHandle(out);
    ZSTD_freeDCtx(dctx);
    if (!ok || !complete) {
        RemoveFile(outputPath);
        if (!ok && failureText.empty()) failureText = "the zstd frame could not be applied";
        return fail(failureCode.c_str(), failureText.empty() ? "the zstd frame could not be applied" : failureText);
    }
    if (total != expectedSize) {
        RemoveFile(outputPath);
        return fail("E_DELTA_OUTPUT", "the patched file has " + std::to_string(total) + " bytes, the manifest says " +
                                          std::to_string(expectedSize));
    }
    std::string resultHash;
    if (!Sha256File(outputPath, resultHash) || resultHash != expectedSha256) {
        RemoveFile(outputPath);
        return fail("E_DELTA_OUTPUT", "the patched file does not match the manifest SHA-256");
    }
    return true;
}

}  // namespace blueward
