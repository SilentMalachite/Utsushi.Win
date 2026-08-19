# Utsushi

A Windows desktop app that converts a multi-page PDF into one PNG (or JPEG) per page.

[![CI](https://github.com/SilentMalachite/Utsushi.Win/actions/workflows/ci.yml/badge.svg)](https://github.com/SilentMalachite/Utsushi.Win/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
![Platform: Windows x64](https://img.shields.io/badge/platform-Windows%20x64-lightgrey)

[日本語](README.md) | [Changelog](CHANGELOG.md) | [Design decisions](docs/decisions/README.md) | [Contributing](CONTRIBUTING.md)

## Why

- **No third-party PDF library.** Rendering is done by `Windows.Data.Pdf`, which ships with Windows.
  Nothing from a third-party PDF engine ends up in the package, so the licence is plain MIT.
- **No installer.** Unzip and run. Nothing is written to the registry.
- **Both a GUI and a CLI.** `Utsushi.exe` for interactive use, `utsushi-cli.exe` for automation.
- **Per-page failures are reported, not swallowed.** You get a list of which pages failed and why.
- **Keyboard and screen-reader friendly.** Every feature is reachable with the keyboard alone.
- **Batch conversion.** Select several PDFs, or point it at a folder and it walks the folder tree.
- **PNG and JPEG.** Resolution is set by DPI, longest edge in pixels, or a scale factor.

Messages in the app are Japanese.

## Download

Grab `Utsushi-<version>-win-x64.zip` from the
[Releases page](https://github.com/SilentMalachite/Utsushi.Win/releases), unzip it and run
`Utsushi.exe`. There is no installer. To build it yourself, see [Building](#building).

## Requirements

| Item | Value |
|---|---|
| OS | Windows 11, and Windows 10 (built against 10.0.17763 and later) |
| CPU | x64 |
| Prerequisites | None. The Windows App SDK and the VC++ runtime are included in the package |

## Using the GUI

1. Run `Utsushi.exe`.
2. Pick a PDF with the file button, or drag one onto the window.
3. Choose an output folder (defaults to the folder the PDF is in).
4. Choose a resolution: by DPI, by longest edge in pixels, or by scale factor.
   The resulting size of page 1 is shown as you type.
5. Optionally set a page range (for example `1-3,7`) and the output file naming.
   A preview of the generated file names is shown.
6. Press Convert. The window stays responsive while it runs, and you can cancel at any time.

Settings are remembered in `%LOCALAPPDATA%\Utsushi\settings.json`.

## Using the CLI

```
utsushi-cli <input.pdf|folder> ... -o <outdir> [options]
```

You can pass any number of PDFs and folders. Folders are searched recursively
(symlinks are not followed; the limit is 1000 files). When more than one PDF is converted,
every image goes into the same output folder and each file name starts with the source PDF's
name (`a.pdf` → `a_01.png`), so `--stem` is only accepted for a single PDF.

| Option | Meaning |
|---|---|
| `--dpi <value>` | Render at this DPI (default 150) |
| `--longest-edge <px>` | Scale so the longest edge is this many pixels |
| `--scale <factor>` | Scale relative to 1:1 (96 dpi) |
| `--pages <range>` | For example `1-3,7`. Empty means every page |
| `--stem <name>` | Leading part of the output file name. Defaults to the input file name |
| `--digits <n>` | Minimum number of digits in the sequence number |
| `--start <n>` | First sequence number (default 1) |
| `--password <text>` | Open a password-protected PDF |
| `--format <format>` | `png` / `jpeg` (default `png`) |
| `--quality <value>` | JPEG quality, 1-100 (default 90) |
| `--transparent` | Render with a transparent background (PNG only) |
| `--overwrite <mode>` | `skip` / `replace` / `rename` (default `skip`) |
| `--workers <count>` | Pages rendered at the same time. `0` = auto (default), `1` = serial |
| `--json` | Write the result to stdout as JSON |

Exit codes: `0` everything succeeded, `1` some pages failed, `2` failed before starting,
`130` cancelled with Ctrl+C.

```powershell
# Convert a 12-page PDF at 150 dpi
utsushi-cli doc.pdf -o out --dpi 150

# Extract only pages 2 and 5, and read the result as JSON
utsushi-cli doc.pdf -o out --pages 2,5 --json

# Convert every PDF under a folder to JPEG
utsushi-cli C:\scans -o out --format jpeg --quality 85
```

For a single PDF, `--json` prints one file's worth of results (the shape with `pages`).
For two or more it prints the batch shape instead, with `files` and `results`.

## Output file names

Files are named `<stem><separator><number>.png`. The number of digits is derived from the page
count, so a 9-page document gives `doc_1.png` and a 10-page document gives `doc_01.png`.
The extension follows the output format, so JPEG gives `.jpg`. In a batch run the stem is the
source PDF's own name and the digit count is decided per file.

Characters Windows forbids in file names (`\ / : * ? " < > |`) become `_`, and reserved names
such as `CON` or `LPT1` get a trailing `_`.

## Known limitations

- **The GUI cannot convert password-protected PDFs.** It tells you the file is protected instead.
  The CLI's `--password` still works.
- Output **dimensions** are identical on every machine, but the **pixel values** differ slightly
  depending on the display scale factor and on how many pages are rendered at once. Windows renders
  PDF pages at a size derived from the display scale, and the result is resampled to the requested
  dimensions.
- PNG and JPEG are the supported output formats. WebP has no encoder on Windows, so it is not offered.
- Up to 1000 PDFs in one run.
- How much faster a run gets depends on the machine. Pages are rendered concurrently, but the
  Windows PDF rasteriser itself is serialised within a process, so on a machine at 100% display
  scale a parallel run takes about as long as a serial one.

## Building

You need:

- Visual Studio 2022 or later, with "Desktop development with C++" and "C++ WinUI app development tools"
- Windows SDK 10.0.22621.0 or later

```powershell
# Restore Catch2 from the vcpkg manifest
powershell -File tools\Restore-Vcpkg.ps1

# Build
msbuild Utsushi.sln /t:Restore /p:Configuration=Release /p:Platform=x64
msbuild Utsushi.sln /p:Configuration=Release /p:Platform=x64

# Generate the test PDFs (some unit tests need them)
powershell -File tools\New-FixturePdf.ps1

# Unit tests
.\build\bin\x64\Release\UtsushiCore.Tests.exe

# Check that UtsushiCore does not depend on WinRT
powershell -File tools\Test-CoreIsWinRTFree.ps1

# CLI end-to-end checks
powershell -File tools\Invoke-E2ETest.ps1

# Produce the distributable ZIP
powershell -File tools\New-ReleasePackage.ps1
```

## Layout

| Project | Role |
|---|---|
| `UtsushiCore` | Conversion core, a static library. Only `src/winrt` touches WinRT |
| `UtsushiCli` | The console app, `utsushi-cli.exe` |
| `UtsushiApp` | The WinUI 3 GUI, `Utsushi.exe` |
| `UtsushiCore.Tests` | Catch2 v3 unit tests |

The specification and development rules live in [`CLAUDE.md`](CLAUDE.md); individual design
decisions are recorded as ADRs under [`docs/decisions/`](docs/decisions/README.md).
Both are written in Japanese.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for the build, test and review workflow.
File bugs and ideas as [Issues](https://github.com/SilentMalachite/Utsushi.Win/issues);
report vulnerabilities through [SECURITY.md](SECURITY.md) instead.
Participation is covered by the [Code of Conduct](CODE_OF_CONDUCT.md).

Issue templates and the day-to-day discussion are in Japanese, but English is welcome too.

## Licence

MIT License. See [LICENSE](LICENSE).

No third-party PDF library is bundled, so redistribution needs no extra licence notices.
The bundled Windows App SDK and VC++ runtime follow Microsoft's redistribution terms.
