#pragma once
// Applies a `zstd --patch-from` frame against the base file already on disk. The decoder is the
// vendored single-file zstd 1.5.7 (third_party/zstd/zstddeclib.c, BSD-3), decoder-only.
//
// The base is read whole because it is the frame's dictionary, then checked against
// `before_sha256` before a single byte of output is produced. Output is streamed to a sibling
// file, capped at the manifest size, and verified by size and SHA-256 before the caller swaps it in.

#include <cstdint>
#include <string>

namespace blueward {

// 512 MiB covers the largest payload (vstring.bytes, 134 MB) with room to spare and keeps the peak
// allocation bounded: base + one zstd window.
inline constexpr std::uint64_t kDeltaBaseLimit = 512ull << 20;
inline constexpr std::uint64_t kDeltaBlobLimit = 512ull << 20;
// zstd --patch-from sizes the window from the target: `windowLog = highbit64(targetSize) + 1`, so a
// 130 MiB payload declares a 256 MiB window (and is written as a single segment). 256 MiB is the
// smallest power of two that admits the real vstring.bytes frame while still bounding the decoder.
inline constexpr int kDeltaWindowLog = 28;

// Reads `basePath`, verifies it against `baseSha256`, decodes `deltaPath` against it and writes
// `outputPath`. The result must be exactly `expectedSize` bytes with `expectedSha256`; on any
// failure the output file is removed and `code` receives E_DELTA_BASE, E_DELTA_APPLY or
// E_DELTA_OUTPUT.
bool ApplyZstdPatch(const std::wstring& basePath, const std::wstring& deltaPath, const std::wstring& outputPath,
                    const std::string& baseSha256, std::uint64_t expectedSize, const std::string& expectedSha256,
                    std::string& error, std::string* code = nullptr);

}  // namespace blueward
