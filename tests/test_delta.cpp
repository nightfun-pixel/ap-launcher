#include "check.h"
#include "helpers.h"
#include "paths.h"

#include <string>

#include "core/delta.h"
#include "core/fileio.h"
#include "core/sha256.h"

namespace {

std::string FixtureBytes(const wchar_t* name) {
    std::string bytes;
    blueward::ReadFileBytes(std::wstring(BLUEWARD_FIXTURES_DIR) + L"\\" + name, bytes, 1u << 20);
    return bytes;
}

std::string HashOf(const std::string& bytes) {
    std::string hex;
    blueward::Sha256String(bytes, hex);
    return hex;
}

// A valid zstd frame that declares a 512 MiB window: one byte past the 256 MiB limit. The body is
// only the header plus an empty last block, so it exercises the window check and nothing else.
std::string WindowTooLargeFrame() {
    std::string frame("\x28\xB5\x2F\xFD", 4);
    frame.push_back(static_cast<char>(0x00));  // no single segment, no content size, no dict ID
    frame.push_back(static_cast<char>((29 - 10) << 3));  // windowLog 29, mantissa 0
    frame.push_back(static_cast<char>(0x01));  // last block, raw, size 0
    frame.push_back('\0');
    frame.push_back('\0');
    return frame;
}

}  // namespace

void RunDeltaTests() {
    const std::string base = FixtureBytes(L"delta-base.bin");
    const std::string target = FixtureBytes(L"delta-target.bin");
    const std::string patch = FixtureBytes(L"delta-patch.zst");
    CHECK(base.size() > 4096);
    CHECK(target.size() > base.size());
    CHECK(!patch.empty());
    CHECK(patch.size() < target.size() / 4);  // the dictionary is doing the work
    const std::wstring basePath = testutil::Path(L"delta-base.bin");
    const std::wstring targetPath = testutil::Path(L"delta-target.bin");
    const std::wstring patchPath = testutil::Path(L"delta-patch.zst");
    const std::wstring outPath = testutil::Path(L"delta-out.bin");
    CHECK(testutil::Write(basePath, base));
    CHECK(testutil::Write(targetPath, target));
    CHECK(testutil::Write(patchPath, patch));
    const std::string baseHash = HashOf(base);
    const std::string targetHash = HashOf(target);

    {
        // Round trip through the vendored decoder: the base is the dictionary, the result is exact.
        std::string error;
        std::string code;
        CHECK_MSG(blueward::ApplyZstdPatch(basePath, patchPath, outPath, baseHash, target.size(), targetHash, error, &code), error);
        CHECK(code.empty());
        CHECK(testutil::Read(outPath) == target);
    }
    {
        // The base on disk is not the one the patch was built against.
        const std::wstring damaged = testutil::Path(L"delta-base-damaged.bin");
        std::string bytes = base;
        bytes[100] = static_cast<char>(bytes[100] ^ 0x5A);
        CHECK(testutil::Write(damaged, bytes));
        CHECK(blueward::RemoveFile(outPath));
        std::string error;
        std::string code;
        CHECK(!blueward::ApplyZstdPatch(damaged, patchPath, outPath, baseHash, target.size(), targetHash, error, &code));
        CHECK_MSG(code == "E_DELTA_BASE", code);
        CHECK(!error.empty());
        CHECK(!testutil::Exists(outPath));

        error.clear();
        code.clear();
        CHECK(!blueward::ApplyZstdPatch(testutil::Path(L"delta-missing.bin"), patchPath, outPath, baseHash, target.size(), targetHash,
                                        error, &code));
        CHECK(code == "E_DELTA_BASE");
        CHECK(!testutil::Exists(outPath));
    }
    {
        // The result is verified by size and hash before the caller sees it.
        std::string error;
        std::string code;
        CHECK(!blueward::ApplyZstdPatch(basePath, patchPath, outPath, baseHash, target.size() + 1, targetHash, error, &code));
        CHECK_MSG(code == "E_DELTA_OUTPUT", code);
        CHECK(!testutil::Exists(outPath));

        error.clear();
        code.clear();
        CHECK(!blueward::ApplyZstdPatch(basePath, patchPath, outPath, baseHash, target.size(), HashOf("other"), error, &code));
        CHECK(code == "E_DELTA_OUTPUT");
        CHECK(!testutil::Exists(outPath));

        error.clear();
        code.clear();
        CHECK(!blueward::ApplyZstdPatch(basePath, patchPath, outPath, baseHash, 1024, targetHash, error, &code));
        CHECK(code == "E_DELTA_OUTPUT");
        CHECK(!testutil::Exists(outPath));
    }
    {
        // A truncated or padded delta blob is a decoder failure, not a silent success.
        const std::wstring shortPath = testutil::Path(L"delta-short.zst");
        const std::wstring longPath = testutil::Path(L"delta-long.zst");
        CHECK(testutil::Write(shortPath, patch.substr(0, patch.size() - 8)));
        std::string padded = patch;
        padded.append(8, 'x');
        CHECK(testutil::Write(longPath, padded));
        std::string error;
        std::string code;
        CHECK(!blueward::ApplyZstdPatch(basePath, shortPath, outPath, baseHash, target.size(), targetHash, error, &code));
        CHECK_MSG(code == "E_DELTA_APPLY", code);
        CHECK(!testutil::Exists(outPath));

        error.clear();
        code.clear();
        CHECK(!blueward::ApplyZstdPatch(basePath, longPath, outPath, baseHash, target.size(), targetHash, error, &code));
        CHECK(code == "E_DELTA_APPLY");
        CHECK(!testutil::Exists(outPath));
    }
    {
        // A frame that asks for a 512 MiB window is refused by the 256 MiB limit.
        const std::wstring framePath = testutil::Path(L"delta-window.zst");
        CHECK(testutil::Write(framePath, WindowTooLargeFrame()));
        std::string error;
        std::string code;
        CHECK(!blueward::ApplyZstdPatch(basePath, framePath, outPath, baseHash, target.size(), targetHash, error, &code));
        CHECK_MSG(code == "E_DELTA_APPLY", code);
        CHECK(!testutil::Exists(outPath));
    }
}
