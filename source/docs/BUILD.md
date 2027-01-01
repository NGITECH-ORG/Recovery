# Build NGITECH Recovery from source

[Polski](BUILD.pl.md) · [Windows user guide](WINDOWS.md)

Extract `NGITECH-Recovery-0.3.0-preview-build.zip` to a healthy disk. Keep the entire folder structure. Build and test away from any disk you intend to recover.

## Windows 10 or 11 x64

Install Visual Studio or Visual Studio Build Tools with **Desktop development with C++**, the x64/x86 MSVC tools, Windows SDK and CMake tools. The build script selects the toolset for the active Visual Studio installation.

| Visual Studio | MSVC toolset | Minimum CMake | Build directory |
|---|---|---|---|
| 2022 | v143 | 3.21 | `build-windows-x64-vs17` |
| 2026 | v145 | 4.2 | `build-windows-x64-vs18` |

Open **Developer Command Prompt** for the selected Visual Studio version. Change to the directory containing `CMakeLists.txt` and `build-windows.cmd`. Run one of the following commands.

**Portable ZIP**

```cmd
build-windows.cmd
```

**Portable ZIP and graphical installer** (requires [Inno Setup](https://jrsoftware.org/inno-setup/downloads) 6.3 or later)

```cmd
build-windows.cmd -Installer
```

The script compiles the GUI and CLI in Release mode, runs CTest, then packages the application. To run the same installer build directly through PowerShell, use this command from the project directory.

```powershell
powershell.exe -NoProfile -File .\packaging\build-windows.ps1 -Installer
```

## Find and test the application

For version `0.3.0-preview`, look in `dist\NGITECH-Recovery-0.3.0-preview-win-x64\`. The script reads `VERSION.txt` and adds a suffix to the output directory if it already exists.

| File | Contents |
|---|---|
| `NGITECH-Recovery-0.3.0-preview-win-x64.zip` | Portable application, guides and synthetic test image |
| `NGITECH-Recovery-0.3.0-preview-setup-win-x64.exe` | Graphical installer, generated with `-Installer` |
| `SHA256SUMS.txt` | SHA-256 checksums of the generated packages |

Extract the portable ZIP. Start `NGITECH-Recovery.exe` for the GUI or run `.\ngi-recovery.exe --help` in PowerShell. Use [the synthetic image walkthrough](../tests/FIXTURE.md) for your first test. Choose an output folder on a different physical disk.

## Troubleshooting

- **MSB8020 or missing v143 in Visual Studio 2026.** Open a fresh VS 2026 Developer Command Prompt and run the script again. Check that the selected instance and toolset shown in the console are correct. For VS 2026, install v145 in that instance through Visual Studio Installer. For VS 2022, use v143.
- **Missing CMake generator.** Run `where.exe cmake.exe` and `cmake.exe --version`. Ensure the first executable on the search path meets the minimum version in the table.
- **ISCC.exe not found.** Supply the actual path to the Inno Setup compiler, for example with this command.

```cmd
build-windows.cmd -Installer -InnoSetupCompiler "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
```

## Optional tests on macOS

With Xcode Command Line Tools and CMake 3.20 or later, run the following from the source directory.

```sh
cmake -S . -B build-local -DCMAKE_BUILD_TYPE=Release
cmake --build build-local --parallel
ctest --test-dir build-local --output-on-failure
```

These tests cover the engine, localization text and CLI. The graphical interface, raw Windows device access and installer require Windows for testing.
