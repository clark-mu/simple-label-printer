# Manual Acceptance Checklist

Automated coverage lives in `tests/` and runs with `./build.sh test`.
This checklist covers Windows-only behavior (UI, printing, DPI) that
cannot run on the Linux build host.

## Build and Artifact

- [ ] `./build.sh all` passes: Linux unit tests, i686 MinGW build, and Win7 import check.
- [ ] `dist/SimpleLabel.exe` launches on Windows 7 SP1 x86, Windows 10, and Windows 11.
- [ ] `dist/presets.json` and `dist/lang/en.json` / `dist/lang/zh-CN.json` exist.
- [ ] The exe still starts after deleting `dist/lang/` (embedded packs must work).

## First Run and Language Detection

- [ ] On a Simplified Chinese Windows, first run shows Chinese UI.
- [ ] On an English Windows, first run shows English UI.
- [ ] `Language → Follow system` / `语言 → 跟随系统` is checked when `settings.json` is absent.
- [ ] `settings.json` is created in the data directory after choosing a language.

## Live Language Switch

- [ ] `Language → English` immediately updates: window title, menus, toolbar, property panel, status bar, About box.
- [ ] `语言 → 简体中文` switches back immediately.
- [ ] Switching language does not mark the document dirty, move elements, or change selection.
- [ ] The language menu is disabled while a print job is running.
- [ ] Restarting the app keeps the last manually chosen language.
- [ ] Choosing `Follow system` writes `"language": "auto"`; the next start follows the Windows UI language.

## External Language Packs

- [ ] Copy a modified `lang/en.json` next to the exe (data directory); restart shows the override.
- [ ] Delete the external file; restart falls back to the embedded pack.
- [ ] Corrupt `lang/en.json`; the app still starts with the embedded pack and writes a log entry.
- [ ] A partial external pack falls back to the embedded same-language pack, then embedded English.
- [ ] A language pack whose filename differs from its `code` still appears in the menu and loads.
- [ ] A language pack with an invalid key/version/JSON is skipped without crashing.

## DPI and Layout

- [ ] 100%, 125%, and 150% display scaling: no toolbar button text is clipped.
- [ ] 100%, 125%, 150%: property panel labels and controls do not overlap.
- [ ] English property panel: `Width`, `Width (mm)`, and `Height (mm)` labels are fully visible at 100/125/150%.
- [ ] Small-label EAN case (for example 20×10 mm label with a 12×6 mm barcode): all four warnings fit in the EAN info box at 100/125/150%.
- [ ] 100%, 125%, 150%: Label Size dialog buttons and fields fit.
- [ ] 100%, 125%, 150%: Print Settings dialog bottom buttons (`Printer Preferences...`, `Print Test Label`, OK, Cancel) fit or the dialog widens.
- [ ] English and Chinese both fit the minimum window size (860×560 at 96 DPI).

## Label Size Dialog

- [ ] Width/height validation errors appear in the active language.
- [ ] Applying a smaller size clamps elements and reports the count.
- [ ] Saving a preset, replacing a same-name preset, and deleting a preset all show localized prompts.
- [ ] Preset name prompt title/label/buttons are localized.

## Print Settings Dialog

- [ ] Printer list, paper form list, orientation choices, and all labels are localized.
- [ ] `Printer Preferences...` opens the driver UI (driver UI language is OS-controlled).
- [ ] `Print Test Label` prints the localized test text and EAN-13.
- [ ] Missing printer / unavailable saved printer / unavailable paper form messages are localized.
- [ ] Offset/copies validation messages are localized.

## Printing

- [ ] Print confirmation dialog shows printer, paper, orientation, and copies in the active language.
- [ ] Progress window shows localized “preparing / printing c/t / cancelling” text.
- [ ] Cancel stops printing between pages and reports cancellation.
- [ ] Success reports the copy count; failure shows the localized error.
- [ ] Physical size check still blocks too-small or oversized paper.
- [ ] Thermal-label blank margins are still accepted (see existing printing behavior).

## EAN-13 and Editing

- [ ] Empty EAN shows the localized “no data” placeholder.
- [ ] Invalid/checksum-wrong EAN shows the localized error and no barcode.
- [ ] Small label / bad module / short bars / tiny digits warnings are localized.
- [ ] Text/EAN add, delete, drag, arrow-key move, Esc cancel, and undo-free behavior are unchanged.
- [ ] Save/open `.lbljson`, default template, and preset files still work with Chinese/English content and paths.

## Command Line

- [ ] `SimpleLabel.exe --lang en` starts in English for this session only.
- [ ] `SimpleLabel.exe --lang zh-CN` starts in Chinese for this session only.
- [ ] `SimpleLabel.exe --lang auto` follows the system language.
- [ ] `SimpleLabel.exe --lang` without a value logs a warning and starts normally.
- [ ] `SimpleLabel.exe --render-sample sample.bmp` writes a BMP with localized sample text.

## Platform-Controlled Chrome (Explicit Exemption)

These are drawn by Windows or the printer driver and follow the Windows UI language, not the app language pack:

- `MessageBox` buttons (OK/Cancel/Yes/No).
- Common file dialog frame and standard buttons.
- Printer driver “Printer Preferences” UI.

## Windows 7 SP1

- [ ] Complete the first-run, language switch, dialogs, EAN, and printing checks on a real Windows 7 SP1 x86 machine.
- [ ] Confirm no missing-API dialog appears at startup (Win7 import check is necessary but not sufficient).
