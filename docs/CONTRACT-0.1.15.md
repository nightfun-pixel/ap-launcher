[English](CONTRACT-0.1.15.md) · [Русский](CONTRACT-0.1.15.ru.md)

# BLUEWARD 0.1.15 — feed compatibility contract

This contract fixes the live regression found after 0.1.14: a schema-2 document carrying
`patch.repair` is rejected by 0.1.13 before it reads the patch block.

## Published documents

- The public `manifest-<revision>-v2.json` must have exactly
  `version, game_version, resource_revision, mode, url, sha256, size, fallback, files` under
  `patch`. It must not carry `repair`.
- The schema-1 `manifest.json` keeps its existing five-file shape and never carries `repair`.
- The repair pack remains the `repair-<revision>` release: one asset per `patch.files[].source`
  plus `repair.json`.

## Implicit repair entries

`FetchFeed` builds `PatchInfo::repair` for a schema-2 patch when the parsed array is empty:

- one `RepairEntry` per `patch.files[]`, in document order;
- `source` = `patch.files[].source`;
- `sha256` = `patch.files[].before_sha256`;
- `size` = `patch.files[].before_size`;
- `url` = `https://github.com/nightfun-pixel/ap-launcher/releases/download/repair-<revision>/<source>`;
- an explicit `patch.repair` array is preserved unchanged;
- a schema-1 fallback stays repair-free.

`IsAllowedRepairUrl` accepts `.r`, `.bytes`, `.assets` and `.hash` assets. The `.hash` exception is
required for the `delta-manifest.hash` payload.

## Tests

- A clean delta v2 served over loopback yields 39 repair entries for the 39 payloads, each with the
  payload's before identity and the canonical repair URL; the schema-1 fallback yields none.
- A repair URL ending in `.hash` parses; `.zip` and an extensionless asset still fail with
  `E_MANIFEST_REPAIR`.
- `RepairFile` and the UI behavior are unchanged from 0.1.14; only the source of the entries moved
  from the document to `patch.files[]`.
