# Contributing to SimpleLabel

Thanks for helping improve SimpleLabel. This project targets **Windows 7 SP1
and later, x86**, uses **C++17 + native Win32/GDI**, and ships as a **static
single executable**. Please keep those constraints.

## Build and test

### Linux (primary cross-compile)

```bash
sudo apt-get install g++-mingw-w64-i686-win32 binutils-mingw-w64-i686
MINGW_PREFIX=/usr ./build.sh all
```

- `./build.sh test` — native Linux unit tests (no Windows needed)
- `./build.sh win` — cross-compile `dist/SimpleLabel.exe`
- `./build.sh all` — unit tests + Windows build + Win7 import check
- `./build.sh clean` — remove `build/`

### Windows / MSYS2 (optional)

`build.sh` targets the Linux cross toolchain (`*-win32` binaries and
`$MINGW_PREFIX/i686-w64-mingw32/include`). On MSYS2, set `CXX32`, `WINDRES`,
`OBJDUMP`, and `MINGW_PREFIX` to match the local MinGW-w64 layout, then run
`./build.sh win`. MSVC is not the primary build path.

## Code guidelines

- C++17, Win32 + GDI only. Do not add GDI+, MFC, Qt, .NET, WebView2, UWP, or
  WinUI.
- Use wide-character Win32 APIs (`W` suffix) and `std::wstring` internally.
- Keep the executable 32-bit, statically linked, and free of new runtime DLLs.
- Do not introduce APIs unavailable on Windows 7 SP1; the Win7 import check is
  part of `./build.sh win`.
- Prefer small, focused changes. Match the existing style and line width.
- Do not commit `build/`, `dist/`, logs, or generated binaries.

## Tests

- Add a failing test before fixing a bug or adding pure logic.
- Run the complete suite before opening a pull request:
  ```bash
  ./build.sh test
  ```
- Windows-only behavior (UI, DPI, printing) is covered by
  [docs/TESTING.md](docs/TESTING.md); mention which items you verified.

## Translations

All user-visible and diagnostic strings live in `lang/en.json` and
`lang/zh-CN.json`. When adding or changing a string:

1. Add the key to **both** files (same key set, same `{0}`/`{1}` placeholders).
2. Keep the key and the `Tr` / `FormatTr` / `SetStatusHint` call on the same
   source line so the audit test can find it.
3. Run `./build.sh test`; it checks key parity, placeholder parity, source key
   references, and that no Chinese literals remain in `src/`.

To add a new language, see [docs/LANGUAGES.md](docs/LANGUAGES.md). You do not
need to rebuild the executable to test an external pack.

## Pull requests

- Keep the change focused and describe the user-visible behavior.
- Update README/CHANGELOG when behavior or setup changes.
- State the platforms and printers tested.
- Do not include credentials, tokens, personal data, or generated binaries.

## Reporting bugs

Please include:

- Windows version and architecture (for example Windows 7 SP1 x86).
- Printer model/driver and connection type (USB/network).
- Steps to reproduce, expected behavior, and actual behavior.
- Whether both English and Chinese UI are affected.
- `simple_label.log` (redact paths if needed).

Printer compatibility reports are especially useful: include the printer model,
driver, paper form, label size, and whether the physical size check passed.

## License

By contributing, you agree that your contribution is licensed under the MIT
License in [LICENSE](LICENSE).
