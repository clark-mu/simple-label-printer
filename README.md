# SimpleLabel

[English](README.md) | [简体中文](README.zh-CN.md)

SimpleLabel is a small native Win32 + GDI label designer and EAN-13 printer for
**Windows 7 SP1 and later (x86)**. It ships as a single static executable with
no Python, .NET, Java, or other runtime dependency. The UI runs in **Simplified
Chinese or English** and can be extended with JSON language packs.

## Features

- **Label canvas in physical units**: widths/heights in `mm`, DPI-aware UI
  scaling (100% / 125% / 150%).
- **Text elements**: add, select, drag, delete; system fonts, 4–144 pt,
  underline, left/center/right alignment, English/Chinese content, automatic
  shrink-to-fit for long text.
- **EAN-13 barcodes**: 12 digits with automatic check digit, 13 digits with
  validation, module width/height/position, quiet zones, guard bars, readable
  digits, and scan warnings for small labels.
- **Label sizes and presets**: `30x10`, `40x20`, `50x30`, `60x40`
  built in; save/replace/delete custom presets in `presets.json`.
- **Templates**: save/open `.lbljson`, atomic writes, default startup template,
  dirty-document prompts.
- **Printing**: enumerate local/connected printers, paper form/custom/current
  settings, portrait/landscape, X/Y offset calibration, copies, background
  printing with progress and cancel, test label, physical paper size checks.
- **Bilingual UI**: follow the Windows UI language, switch live from the
  Language menu, persist the choice in `settings.json`, override with
  `--lang`, and add community languages through external `lang/*.json` packs.
- **Offline**: no telemetry and no network access.

## Requirements

- Windows 7 SP1, Windows 8.1, Windows 10, or Windows 11 (x86 build; runs on
  x64 Windows through WOW64).
- No runtime installation. The release is a static single `.exe`.

## Download

Use the [Releases](../../releases) page. Unzip the archive and run
`SimpleLabel.exe`. The `lang/` folder is optional because the built-in packs are
embedded. If the exe folder is the writable data directory, a `lang/` folder
there overrides the embedded packs; otherwise place external packs under
`%APPDATA%\SimpleLabel\lang\`.

## Build

### Linux cross-compile (primary)

Required: `i686-w64-mingw32-g++-win32` (GCC 13 tested), `windres`, `objdump`,
and a native `g++` for unit tests. On Ubuntu:

```bash
sudo apt-get install g++-mingw-w64-i686-win32 binutils-mingw-w64-i686
MINGW_PREFIX=/usr ./build.sh all
```

`build.sh` defaults to `/usr`; override it with `MINGW_PREFIX` when your
toolchain lives elsewhere (for example a local MinGW-w64 installation).

| Command | Result |
|---|---|
| `./build.sh test` | native Linux unit tests |
| `./build.sh win` | `dist/SimpleLabel.exe`, `dist/presets.json`, `dist/lang/` |
| `./build.sh all` | tests + Windows build + Win7 import check |
| `./build.sh clean` | remove `build/` |

The Windows build embeds `lang/en.json` and `lang/zh-CN.json` as RCDATA and
runs `tools/check-win7-imports.sh` to reject non-Win7 imports.

### Windows / MSYS2 (optional)

`build.sh` is written for the Linux cross toolchain (`*-win32` binaries and
`$MINGW_PREFIX/i686-w64-mingw32/include`). On MSYS2, set `CXX32`, `WINDRES`,
`OBJDUMP`, and `MINGW_PREFIX` to match your MinGW-w64 installation, then run
`./build.sh win`. MSVC is not the primary build path; the release build is
produced by the Linux cross-compile.

### Sample label without a printer

```bash
SimpleLabel.exe --render-sample sample.bmp
```

This writes a 203 dpi BMP with text and EAN-13, useful for scanner checks.

## Usage

- Toolbar: New / Open / Save; Add Text / Add Barcode / Delete; Label Size;
  Print; `+` / `−` zoom. Ctrl+mouse wheel zooms; middle-drag pans when zoomed.
- Property panel: edit text content, font, size, underline, alignment, X/Y and
  width. EAN-13 elements expose digits, width, height, X/Y, module width and
  scan warnings.
- EAN-13: enter 12 digits to calculate the check digit, or 13 digits to
  validate it. Invalid or empty values block printing; small labels show scan
  warnings.
- Printing: **File → Print Settings…** selects printer, paper, orientation,
  offset (`-10..10 mm`) and copies (`1..999`). **Print Test Label** helps with
  alignment. **File → Print…** prints the current label.
- Language: **Language** menu switches immediately. **Follow system** uses the
  Windows UI language. The choice is stored in `settings.json`.
- Command line: `--lang en`, `--lang zh-CN`, or `--lang auto` override the
  language for the current session without saving it.

## Languages

Built-in packs:

- `en` — English
- `zh-CN` — Simplified Chinese

External packs are read from the `lang/` folder in the data directory (next to
the exe when writable, otherwise `%APPDATA%\SimpleLabel\lang\`). A pack with the
same `code` overrides the embedded pack; missing keys fall back to the embedded
same-language pack, then embedded English.

See [docs/LANGUAGES.md](docs/LANGUAGES.md) for the JSON schema, key naming,
placeholders, auto-detection rules, and a step-by-step guide to adding a
language.

Windows-owned chrome (message-box buttons, the common file-dialog frame, and
printer-driver preference dialogs) follows the Windows UI language, not the
app language pack.

## Data files

The app prefers its own folder as the data directory; if that folder is not
writable (for example `C:\Program Files`), it uses
`%APPDATA%\SimpleLabel\`:

| File | Purpose |
|---|---|
| `presets.json` | label size presets |
| `config.json` | printer, paper mode/form, orientation, offset, copies |
| `settings.json` | language (`auto` or a pack code) |
| `default.lbljson` | optional startup template |
| `simple_label.log` | startup/error log (rotated to `.old` above 1 MB) |
| `lang/*.json` | optional external language packs |

Templates (`.lbljson`) and sample BMPs can be saved anywhere writable.

## Printing notes and limitations

- A physical paper-size check runs before printing. Paper smaller than the
  label, or much larger than the label, is rejected; correct it in Print
  Settings or Printer Preferences.
- Thermal label paper often includes left/right blank margins (for example a
  30 mm label on 32.5 mm paper). This is allowed; use X/Y offset to calibrate.
- Landscape printing depends on how the driver interprets `DEVMODE`; if a
  landscape print is wrong, use portrait or set the form in Printer
  Preferences.
- The program creates printer DCs through `WINSPOOL` first, then falls back to
  the printer name and current settings. Diagnostics go to `simple_label.log`.
- At 800×600 with 125% display scaling the toolbar may exceed the available
  width; 1024×768 or larger is recommended.
- Windows 7 SP1 printing must be verified on a real machine; the Linux build
  host cannot exercise GDI printing.

## Testing

```bash
./build.sh test   # native unit tests, including language pack parity and source audits
./build.sh all    # tests + cross build + Win7 import check
```

Manual Windows acceptance (both languages, DPI, dialogs, printing, Win7 SP1)
is documented in [docs/TESTING.md](docs/TESTING.md).

## Contributing

Bug reports, printer compatibility reports, translations, and pull requests are
welcome. See [CONTRIBUTING.md](CONTRIBUTING.md) and
[docs/LANGUAGES.md](docs/LANGUAGES.md).

Please keep the project constraints: C++17, native Win32/GDI, static 32-bit
single executable, Windows 7 SP1 compatibility, and no new runtime
dependencies.

## License

MIT. See [LICENSE](LICENSE).

Third-party: [cJSON](https://github.com/DaveGamble/cJSON) (MIT), vendored under
`third_party/cJSON/`.

## Changelog

See [CHANGELOG.md](CHANGELOG.md).
