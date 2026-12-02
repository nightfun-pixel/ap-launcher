[English](RELEASE-NOTES-TEMPLATE.md) · [Русский](RELEASE-NOTES-TEMPLATE.ru.md)

# Release note template

Every release note answers four questions, in this order: what changed, who can install it, what
happens to people who cannot, and what the artifact is. Copy the block below and fill it; do not add
sections before it.

## The block

```markdown
# BLUEWARD <version>

<One paragraph: the user-visible change and why it exists.>

> Status: <source complete, not published | published as launcher-v<version> on <date> and Latest>.

## What changed

- <File or area>: <behaviour, in one line.>
- ...

## Compatibility

<The clause below, filled in.>

## Artifact

| File | Size | SHA-256 |
| --- | ---: | --- |
| `BLUEWARD.exe` | <bytes from dist> | `<hash of the published binary>` |
```

## The compatibility clause

Name the oldest launcher version that can install the release, and say what the newer one does for
everybody else. Three shapes:

| Release | Clause |
| --- | --- |
| schema 1, 5..16 payloads | «Installed by every BLUEWARD version; the schema 1 document is unchanged.» |
| schema 2 delta, 5..16 payloads | «Installed by 0.1.10 and newer; 0.1.9 and older install the same release from the schema 1 full archive.» |
| schema 2, more than 16 payloads | «<N> payloads; installed by 0.1.11 and newer. 0.1.9 and 0.1.10 keep the r14 patch and update themselves to 0.1.11 first.» |

Never write «all versions», «любая версия» or «everyone» for a wide set: the 0.1.9/0.1.10 parser
refuses a schema 1 document above 16 files, and those clients only reach the wide document after the
self-update. The rule and the publication order are in `studio/docs/LAUNCHER_RELEASE.md`, section
«Old launchers and more than 16 payloads».

## What a note never claims

- that the patch is undetected or safe from ACE — it is untested;
- that a file patch cannot be seen by the game — only the overlay avoids a write;
- a hash that was not read from the published asset or from `dist\BLUEWARD.exe`;
- a payload count that is not the `files[]` length of the shipped manifest.
