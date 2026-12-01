#pragma once
// Minimal Electron asar reader and writer. The archive is a 8-byte prefix, a JSON header and a
// data area: [u32 4][u32 headerBytes][u32 payloadBytes][u32 jsonBytes][json][pad][file data...].
// File offsets in the header are relative to the first data byte. Only what the launcher patch
// needs is implemented: parse, list, read one entry, and rebuild the archive with a few entries
// replaced. Links and unpacked entries are preserved as metadata and never copied.

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/json.h"

namespace blueward {

inline constexpr std::uint64_t kAsarMaxHeader = 64ull << 20;
inline constexpr std::uint64_t kAsarMaxEntry = 1ull << 30;
inline constexpr std::size_t kAsarMaxEntries = 400000;

struct AsarFile {
    std::string path;  // forward slashes, no leading slash
    std::uint64_t size = 0;
    std::uint64_t offset = 0;
    bool unpacked = false;
};

class Asar {
public:
    bool Open(const std::wstring& path, std::string& error);
    const std::wstring& path() const { return path_; }
    std::uint64_t dataOffset() const { return dataOffset_; }
    const std::vector<AsarFile>& files() const { return files_; }
    const AsarFile* Find(std::string_view path) const;

    bool Read(const AsarFile& file, std::string& out, std::string& error) const;
    bool ReadPath(std::string_view path, std::string& out, std::string& error) const;

    // Writes a new archive to `outPath`: every entry is copied in its original data order and
    // each path in `replacements` (forward slashes) is written from the given bytes instead.
    // A replacement that names no entry fails the call. Changed entries lose their integrity
    // block, because its hash no longer describes the bytes.
    bool WriteWith(const std::vector<std::pair<std::string, std::string>>& replacements, const std::wstring& outPath,
                   std::string& error);

private:
    std::wstring path_;
    Json header_;
    std::uint64_t dataOffset_ = 0;
    std::vector<AsarFile> files_;
};

// Builds a fresh archive from a flat list of entries. Used by the tests to create a synthetic
// launcher; the product never calls it.
bool CreateAsar(const std::vector<std::pair<std::string, std::string>>& files, const std::wstring& outPath,
                std::string& error);

}  // namespace blueward
