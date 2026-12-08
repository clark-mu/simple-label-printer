# Language Packs

SimpleLabel ships with embedded `en` and `zh-CN` packs. Additional languages can
be added as JSON files without rebuilding the executable.

## Where packs live

The app reads external packs from the `lang/` folder in its data directory:

- `<exe folder>\lang\*.json` when the exe folder is writable.
- `%APPDATA%\SimpleLabel\lang\*.json` otherwise (for example when installed
  under `C:\Program Files`).

A pack whose `code` matches a built-in pack overrides that built-in pack. Packs
with new codes appear in the **Language** menu.

## JSON format

```json
{
  "version": 1,
  "code": "de",
  "name": "Deutsch",
  "strings": {
    "app.name": "SimpleLabel",
    "menu.file": "&Datei",
    "status.print_done": "Gedruckt: {0}"
  }
}
```

Rules:

- `version` must be `1`.
- `code` must match `[A-Za-z0-9-]{2,20}` (for example `de`, `pt-BR`, `zh-TW`).
- `name` is the menu label, written in the language itself (endonym).
- `strings` is an object of ASCII keys to string values.
- Keys match `[a-z0-9_.-]+` and are at most 128 bytes.
- Values are at most 4096 wide characters.
- At most 2000 keys; files are limited to 1 MiB.
- A UTF-8 BOM is accepted.
- Duplicate keys: the last one wins.
- Unknown fields are ignored.

## Keys and placeholders

Keys use `<area>.<name>`:

`app.*`, `menu.*`, `button.*`, `panel.*`, `field.*`, `dialog.*`, `msg.*`,
`status.*`, `error.*`, `warning.*`, `print.*`, `printer.*`, `ean.*`, `about.*`,
`file_dialog.*`, `language.*`.

Placeholders are `{0}`, `{1}`, … and must match the English pack exactly. Do not
translate the placeholder text itself. Example:

English:

```json
"msg.printer_unavailable": "The last printer \"{0}\" is unavailable. Please select another."
```

Simplified Chinese:

```json
"msg.printer_unavailable": "上次使用的打印机 \"{0}\" 不可用，请重新选择。"
```

Both packs must have the same placeholder set for each key.

## Fallback chain

For the active language code:

1. External pack with that `code` (if present).
2. Embedded pack with that `code` (if the language is built in).
3. Embedded English pack.
4. The key itself (defensive only; built-in packs must not hit this).

Partial external packs are allowed: missing keys use the embedded same-language
pack, then embedded English. An external `en.json` affects only the active
English language; it is not used as the global fallback for other languages.

## System language detection

When `settings.json` contains `"language": "auto"`, the app reads the Windows UI
language (for example `de-DE`) and tries:

1. The full tag (`de-DE`).
2. The primary language (`de`).
3. Embedded English.

Chinese special cases:

- Simplified Chinese → `zh-CN`.
- Traditional Chinese (`zh-TW`, `zh-HK`, `zh-MO`) → external `zh-TW` if present,
  otherwise `zh-CN`.

A pack for a language outside this list still works by manual selection in the
Language menu. The file name does not have to equal `code`; the `code` field is
authoritative. If two files declare the same code, the first valid file by file
name is used.

## Adding a language

1. Copy `lang/en.json` to `<code>.json` (for example `lang/de.json`).
2. Set `code` and `name`.
3. Translate the values, keeping every key and placeholder.
4. Place the file in the data directory's `lang/` folder.
5. Restart (or open the Language menu) and select the language.
6. Optionally send a pull request adding `lang/<code>.json`; built-in embedding
   requires adding it to `build.sh` (generated RCDATA), `src/resource.h`,
   `src/i18n_win.cpp` (`kEmbeddedPacks`), and both parity/source-audit tests.

Partial translations are acceptable for external packs, but a built-in pack
must be complete.

## Testing

```bash
./build.sh test
```

The tests verify:

- `lang/en.json` and `lang/zh-CN.json` parse and have identical keys.
- Values are non-empty and placeholder sets match.
- Every `Tr` / `FormatTr` / `SetStatusHint` key used in `src/` exists in both
  packs.
- No Chinese literals remain in `src/` source code (comments are exempt).

External packs are not unit-tested because they live outside the repository;
test them manually by placing them in `lang/` and restarting.

## Platform-controlled text

Message-box buttons (OK/Cancel/Yes/No), the common file-dialog frame, and
printer-driver preference dialogs are drawn by Windows or the driver and follow
the Windows UI language. They are not part of the language pack.
