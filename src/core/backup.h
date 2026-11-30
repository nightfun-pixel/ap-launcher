#pragma once
// Originals live outside the game tree: <state>\originals\<revision>\<basename>.apbak, described by
// <state>\originals\index.json. The legacy sibling `<target>.apbak` is no longer written; it is only
// read by the first-run migration and as a restore fallback.

#include <cstdint>
#include <string>
#include <vector>

namespace blueward {

inline constexpr const wchar_t* kBackupSuffix = L".apbak";
inline constexpr int kOriginalsIndexSchema = 1;

// The legacy sibling path, kept for migration and restore fallback only.
std::wstring BackupPathFor(const std::wstring& target);
std::wstring OriginalsRoot(const std::wstring& stateRoot);
std::wstring OriginalsIndexPath(const std::wstring& stateRoot);

// `<revision>\<basename>.apbak`, the relative form stored in install.json and the journal.
// The revision must be 1..12 digits and the basename must be a single Windows-safe name.
bool OriginalsRelative(const std::string& revision, const std::string& target, std::string& out, std::string& error);
// The absolute slot below the state root. Anything that would escape `originals\` is refused.
bool OriginalsPath(const std::wstring& stateRoot, const std::string& revision, const std::string& target, std::wstring& out,
                   std::string& error);
// Resolves a stored relative path; `..`, an absolute path, a drive letter, a forward slash and a
// third path segment are refused.
bool ResolveOriginalsRelative(const std::wstring& stateRoot, const std::string& relative, std::wstring& out, std::string& error);

struct OriginalEntry {
    std::string target, stored, beforeSha256, revision, patchVersion, storedAt, origin;
    std::uint64_t beforeSize = 0;
};

// A missing or damaged index reads as an empty list; the files themselves stay authoritative.
void ReadOriginalsIndex(const std::wstring& stateRoot, std::vector<OriginalEntry>& entries);
// Replaces the entry with the same target (case-insensitive) or appends it, then writes atomically.
bool UpsertOriginal(const std::wstring& stateRoot, const OriginalEntry& entry, std::string& error);
// Removes the entries of the given targets; a missing index is not an error.
bool RemoveOriginals(const std::wstring& stateRoot, const std::vector<std::string>& targets, std::string& error);

// Copies target -> backup when the backup does not exist yet. `created` is false when an existing
// backup was kept. An existing backup is never overwritten.
bool BackupOnce(const std::wstring& target, const std::wstring& backup, bool& created, std::string& error);

// Atomic backup -> target copy (sibling temporary + MoveFileEx). Keeps the backup file.
bool RestoreOne(const std::wstring& backup, const std::wstring& target, std::string& error);

}  // namespace blueward
