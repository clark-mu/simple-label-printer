# Changelog

## v1.0.0

Initial open-source release.

### Features

- Native Win32 + GDI label designer and EAN-13 printer for Windows 7 SP1+
  (x86, static single executable).
- Text elements: fonts, sizes, underline, alignment, drag/delete, English and
  Chinese content, shrink-to-fit.
- EAN-13: 12/13-digit validation, automatic check digit, module geometry,
  quiet zones, readable digits, scan warnings.
- Label size presets (`30x10`, `40x20`, `50x30`, `60x40`) with save/replace/
  delete.
- `.lbljson` save/open, atomic writes, default startup template, dirty prompts.
- Printer enumeration, paper form/custom/current settings, orientation,
  offset, copies, background printing with progress/cancel, test label,
  physical paper size checks.
- Runtime Simplified Chinese / English UI; follows the Windows UI language,
  live language menu, `settings.json` persistence, `--lang` override, and
  external `lang/*.json` packs with embedded fallback.
- CLI `--render-sample` for producing a 203 dpi sample BMP.

### Build and project

- Linux cross-compile with MinGW-w64 i686-win32, native Linux unit tests, and
  a Win7 import check.
- GitHub Actions builds `dist/` and creates a Windows release zip on tags.
- MIT license; cJSON vendored under `third_party/cJSON/`.

### Known limitations

- Windows 7 SP1 real-machine printing must be verified manually.
- Landscape printing depends on the printer driver's `DEVMODE` handling.
- At 800×600 with 125% scaling the toolbar may exceed the window width.
