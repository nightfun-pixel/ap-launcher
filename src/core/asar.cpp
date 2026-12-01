#include "core/asar.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <map>

#include "core/fileio.h"

namespace blueward {
namespace {

constexpr std::size_t kCopyChunk = 1u << 20;

bool ReadAt(HANDLE file, std::uint64_t offset, std::size_t size, std::string& out) {
    out.assign(size, '\0');
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(file, position, nullptr, FILE_BEGIN)) return false;
    std::size_t done = 0;
    while (done < size) {
        const DWORD want = static_cast<DWORD>(std::min<std::size_t>(size - done, 1u << 24));
        DWORD got = 0;
        if (!ReadFile(file, out.data() + done, want, &got, nullptr) || got == 0) return false;
        done += got;
    }
    return true;
}

bool WriteAll(HANDLE file, const void* data, std::size_t size) {
    const auto* bytes = static_cast<const char*>(data);
    std::size_t done = 0;
    while (done < size) {
        const DWORD want = static_cast<DWORD>(std::min<std::size_t>(size - done, 1u << 24));
        DWORD wrote = 0;
        if (!WriteFile(file, bytes + done, want, &wrote, nullptr) || wrote == 0) return false;
        done += wrote;
    }
    return true;
}

void PutU32(std::string& out, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<char>((value >> (8 * i)) & 0xFF));
}

std::uint32_t GetU32(const char* data) {
    const auto* p = reinterpret_cast<const unsigned char*>(data);
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

// Resolves "a/b/c" under {"files":{...}}.
Json* ResolveNode(Json& root, const std::string& path) {
    Json* node = &root;
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t slash = path.find('/', start);
        const std::string part = path.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        Json* files = node->Find("files");
        if (!files || !files->isObject()) return nullptr;
        Json* next = nullptr;
        for (const auto& member : files->members())
            if (member.first == part) next = const_cast<Json*>(&member.second);
        if (!next) return nullptr;
        node = next;
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return node;
}

bool IsDirectory(const Json& node) { return node.Find("files") != nullptr; }

struct CollectContext {
    std::vector<AsarFile>* files = nullptr;
    bool ok = true;
};

void Collect(const Json& dir, const std::string& prefix, int depth, CollectContext& context) {
    if (!context.ok) return;
    if (depth > 64) {
        context.ok = false;
        return;
    }
    const Json* files = dir.Find("files");
    if (!files || !files->isObject()) {
        context.ok = false;
        return;
    }
    for (const auto& member : files->members()) {
        const Json& node = member.second;
        const std::string path = prefix.empty() ? member.first : prefix + "/" + member.first;
        if (IsDirectory(node)) {
            Collect(node, path, depth + 1, context);
            continue;
        }
        if (node.Find("link")) continue;  // a symlink entry carries no data
        const Json* size = node.Find("size");
        if (!size || !size->isNumber()) {
            context.ok = false;
            return;
        }
        AsarFile file;
        file.path = path;
        file.size = static_cast<std::uint64_t>(size->asInt(0));
        const Json* offset = node.Find("offset");
        if (offset) {
            if (offset->isString()) {
                std::uint64_t value = 0;
                for (char c : offset->asString()) {
                    if (c < '0' || c > '9') {
                        context.ok = false;
                        return;
                    }
                    value = value * 10 + static_cast<std::uint64_t>(c - '0');
                }
                file.offset = value;
            } else if (offset->isNumber()) {
                file.offset = static_cast<std::uint64_t>(offset->asInt(0));
            } else {
                context.ok = false;
                return;
            }
        }
        const Json* unpacked = node.Find("unpacked");
        file.unpacked = unpacked && unpacked->asBool(false);
        if (context.files->size() >= kAsarMaxEntries) {
            context.ok = false;
            return;
        }
        context.files->push_back(file);
    }
}

// Serialises the header and writes the archive. `contents[i]` substitutes `files[i]` when set.
bool EmitArchive(Json& header, std::vector<AsarFile>& files, const std::vector<const std::string*>& contents,
                 HANDLE source, std::uint64_t sourceData, const std::wstring& outPath, std::string& error) {
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < files.size(); ++i)
        if (!files[i].unpacked) order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return files[a].offset < files[b].offset;
    });

    // The original data ranges are needed while copying; the pass below rewrites offsets.
    std::vector<std::uint64_t> sourceOffset(files.size(), 0);
    std::vector<std::uint64_t> sourceSize(files.size(), 0);
    for (std::size_t i = 0; i < files.size(); ++i) {
        sourceOffset[i] = files[i].offset;
        sourceSize[i] = files[i].size;
    }

    std::uint64_t cursor = 0;
    for (std::size_t index : order) {
        Json* node = ResolveNode(header, files[index].path);
        if (!node) {
            error = "E_ASAR_HEADER";
            return false;
        }
        const std::uint64_t size = contents[index] ? static_cast<std::uint64_t>(contents[index]->size()) : files[index].size;
        node->Set("size", Json::Int(static_cast<std::int64_t>(size)));
        node->Set("offset", Json::String(std::to_string(cursor)));
        if (contents[index]) node->Erase("integrity");
        files[index].offset = cursor;
        files[index].size = size;
        cursor += size;
    }

    const std::string json = DumpJsonCompact(header);
    const std::uint32_t jsonBytes = static_cast<std::uint32_t>(json.size());
    const std::uint32_t pad = (4 - (jsonBytes % 4)) % 4;
    const std::uint32_t payloadBytes = 4 + jsonBytes + pad;
    const std::uint32_t headerBytes = 4 + payloadBytes;
    if (headerBytes > kAsarMaxHeader) {
        error = "E_ASAR_HEADER";
        return false;
    }

    HANDLE out = CreateFileW(outPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) {
        MakeDirs(ParentDir(outPath));
        out = CreateFileW(outPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    if (out == INVALID_HANDLE_VALUE) {
        error = "E_ASAR_WRITE";
        return false;
    }

    std::string prefix;
    PutU32(prefix, 4);
    PutU32(prefix, headerBytes);
    PutU32(prefix, payloadBytes);
    PutU32(prefix, jsonBytes);
    std::string padded = json;
    padded.append(pad, '\0');

    bool ok = WriteAll(out, prefix.data(), prefix.size()) && WriteAll(out, padded.data(), padded.size());
    std::vector<char> buffer(kCopyChunk);
    for (std::size_t index : order) {
        if (!ok) break;
        if (contents[index]) {
            ok = WriteAll(out, contents[index]->data(), contents[index]->size());
            continue;
        }
        if (source == INVALID_HANDLE_VALUE || source == nullptr) {
            ok = false;
            break;
        }
        std::uint64_t left = sourceSize[index];
        std::uint64_t offset = sourceData + sourceOffset[index];
        while (left > 0 && ok) {
            const DWORD want = static_cast<DWORD>(std::min<std::uint64_t>(left, buffer.size()));
            LARGE_INTEGER position{};
            position.QuadPart = static_cast<LONGLONG>(offset);
            if (!SetFilePointerEx(source, position, nullptr, FILE_BEGIN)) {
                ok = false;
                break;
            }
            DWORD got = 0;
            if (!ReadFile(source, buffer.data(), want, &got, nullptr) || got == 0) {
                ok = false;
                break;
            }
            ok = WriteAll(out, buffer.data(), got);
            offset += got;
            left -= got;
        }
    }

    if (ok) ok = FlushFileBuffers(out) != 0;
    CloseHandle(out);
    if (!ok) {
        DeleteFileW(outPath.c_str());
        if (error.empty()) error = "E_ASAR_WRITE";
    }
    return ok;
}

}  // namespace

bool Asar::Open(const std::wstring& path, std::string& error) {
    path_ = path;
    header_ = Json();
    files_.clear();
    dataOffset_ = 0;

    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = "E_ASAR_OPEN";
        return false;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size)) {
        CloseHandle(file);
        error = "E_ASAR_OPEN";
        return false;
    }
    std::string head;
    bool ok = size.QuadPart >= 16 && ReadAt(file, 0, 16, head);
    if (!ok || GetU32(head.data()) != 4) {
        CloseHandle(file);
        error = "E_ASAR_HEADER";
        return false;
    }
    const std::uint32_t headerBytes = GetU32(head.data() + 4);
    if (headerBytes < 8 || headerBytes > kAsarMaxHeader || static_cast<std::uint64_t>(headerBytes) + 8 > static_cast<std::uint64_t>(size.QuadPart)) {
        CloseHandle(file);
        error = "E_ASAR_HEADER";
        return false;
    }
    std::string header;
    ok = ReadAt(file, 8, headerBytes, header);
    CloseHandle(file);
    if (!ok) {
        error = "E_ASAR_HEADER";
        return false;
    }
    const std::uint32_t payloadBytes = GetU32(header.data());
    const std::uint32_t jsonBytes = GetU32(header.data() + 4);
    if (payloadBytes + 4 != headerBytes || jsonBytes > headerBytes - 8) {
        error = "E_ASAR_HEADER";
        return false;
    }
    std::string parseError;
    if (!ParseJson(std::string_view(header.data() + 8, jsonBytes), header_, parseError)) {
        error = "E_ASAR_HEADER";
        return false;
    }
    dataOffset_ = 8 + headerBytes;

    CollectContext context;
    context.files = &files_;
    Collect(header_, "", 0, context);
    if (!context.ok) {
        error = "E_ASAR_HEADER";
        return false;
    }
    return true;
}

const AsarFile* Asar::Find(std::string_view path) const {
    for (const AsarFile& file : files_)
        if (file.path == path) return &file;
    return nullptr;
}

bool Asar::Read(const AsarFile& file, std::string& out, std::string& error) const {
    out.clear();
    if (file.unpacked) {
        error = "E_ASAR_UNPACKED";
        return false;
    }
    if (file.size > kAsarMaxEntry) {
        error = "E_ASAR_TOO_LARGE";
        return false;
    }
    HANDLE handle = CreateFileW(path_.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        error = "E_ASAR_OPEN";
        return false;
    }
    const bool ok = ReadAt(handle, dataOffset_ + file.offset, static_cast<std::size_t>(file.size), out);
    CloseHandle(handle);
    if (!ok) {
        error = "E_ASAR_READ";
        return false;
    }
    return true;
}

bool Asar::ReadPath(std::string_view path, std::string& out, std::string& error) const {
    const AsarFile* file = Find(path);
    if (!file) {
        error = "E_ASAR_NOT_FOUND";
        return false;
    }
    return Read(*file, out, error);
}

bool Asar::WriteWith(const std::vector<std::pair<std::string, std::string>>& replacements, const std::wstring& outPath,
                     std::string& error) {
    std::vector<const std::string*> contents(files_.size(), nullptr);
    for (const auto& replacement : replacements) {
        std::size_t index = files_.size();
        for (std::size_t i = 0; i < files_.size(); ++i) {
            if (files_[i].path == replacement.first) {
                index = i;
                break;
            }
        }
        if (index == files_.size()) {
            error = "E_ASAR_NOT_FOUND";
            return false;
        }
        if (contents[index]) {
            error = "E_ASAR_DUPLICATE";
            return false;
        }
        contents[index] = &replacement.second;
    }

    HANDLE source = CreateFileW(path_.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (source == INVALID_HANDLE_VALUE) {
        error = "E_ASAR_OPEN";
        return false;
    }
    const bool ok = EmitArchive(header_, files_, contents, source, dataOffset_, outPath, error);
    CloseHandle(source);
    return ok;
}

bool CreateAsar(const std::vector<std::pair<std::string, std::string>>& files, const std::wstring& outPath,
                std::string& error) {
    Json header = Json::Object();
    header.Set("files", Json::Object());
    std::vector<AsarFile> entries;
    std::vector<const std::string*> contents;

    for (const auto& item : files) {
        Json* node = &header;
        std::size_t start = 0;
        bool bad = false;
        while (true) {
            const std::size_t slash = item.first.find('/', start);
            const std::string part = item.first.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
            if (part.empty()) {
                bad = true;
                break;
            }
            Json* dirFiles = node->Find("files");
            if (!dirFiles || !dirFiles->isObject()) {
                bad = true;
                break;
            }
            Json* next = nullptr;
            for (const auto& member : dirFiles->members())
                if (member.first == part) next = const_cast<Json*>(&member.second);
            if (!next) {
                Json child = Json::Object();
                if (slash != std::string::npos) child.Set("files", Json::Object());
                dirFiles->Set(part, std::move(child));
                for (const auto& member : dirFiles->members())
                    if (member.first == part) next = const_cast<Json*>(&member.second);
            }
            if (!next) {
                bad = true;
                break;
            }
            node = next;
            if (slash == std::string::npos) break;
            if (!node->Find("files")) node->Set("files", Json::Object());
            start = slash + 1;
        }
        if (bad || IsDirectory(*node)) {
            error = "E_ASAR_PATH";
            return false;
        }
        AsarFile entry;
        entry.path = item.first;
        entry.size = item.second.size();
        entries.push_back(entry);
        contents.push_back(&item.second);
    }

    return EmitArchive(header, entries, contents, nullptr, 0, outPath, error);
}

}  // namespace blueward
