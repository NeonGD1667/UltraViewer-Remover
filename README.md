# UltraViewer Remover

A modern Windows utility built with C++26 and Slint.

## Features

- Read-only Deep Scan (product Registry keys, services, startup entries, user data, known install files, WER traces and processes)
- Three-option cleanup flow: complete backup + verified vendor uninstall, uninstall without backup, or Cancel
- Separate, explicitly confirmed post-uninstall Force Cleanup with exact path and service identity checks
- x86 and x64 MSI packages plus EXE bootstrapper installers built with WiX Toolset v5
- Cleanup preview with protected-by-default residual candidates
- Audit history in text, JSONL and CSV formats
- Windows system diagnostics
- Windows environment diagnostics (edition, build, architecture, elevation and SCM access)
- Bounded audit findings using C++26 `std::inplace_vector` when supported by the active standard library
- Windows Registry inspection
- Windows service inspection
- Startup Run/RunOnce and current-user Startup-folder inspection
- Product-named AppData/ProgramData folder and known install-file inspection
- Windows Error Reporting folder-name inspection (metadata only)
- Running process inspection
- Persistent audit history in the user's Local AppData folder
- Modern desktop UI

## Tech Stack

- C++26
- Slint UI
- CMake
- Windows API

## Requirements

- Windows 10 or newer
- CMake 4.2+
- Visual Studio 2026 with the C++ workload
- A C++26-capable compiler
- Git

## Build

The project uses the **Visual Studio 18 2026** CMake generator for both x86 and x64. CMake 4.2 or newer is required because Visual Studio 2026 generator support was added in CMake 4.2.

```powershell
# x64
cmake --preset windows-x64
cmake --build --preset release-x64 --parallel
ctest --preset test-x64

# x86
cmake --preset windows-x86
cmake --build --preset release-x86 --parallel
ctest --preset test-x86
```

GitHub Actions uses the same presets as local builds, preventing the CI generator and the developer presets from drifting apart. It then packages four installer outputs: `UltraViewerRemover-x86.msi`, `UltraViewerRemover-Setup-x86.exe`, `UltraViewerRemover-x64.msi`, and `UltraViewerRemover-Setup-x64.exe`.
## Activity History

Each completed audit is appended to:

```text
%LOCALAPPDATA%\UltraViewerRemover\activity.log
```

The log records the local timestamp, audit result, and report details. It is stored per Windows user and is not uploaded anywhere.

## Project Structure

```text
include/core/       Core interfaces
src/core/           Core implementations
src/ui/             Slint UI
src/main.cpp        Application entry point
```

## Deep Scan

See [docs/DEEP-SCAN.md](docs/DEEP-SCAN.md) for exact scan locations, result semantics and limitations.

## Removal flow

**Backup** exports exact UltraViewer-related Registry keys and copies exact product-named data folders to `%LOCALAPPDATA%\\UltraViewerRemover\\Backups` before launching the verified vendor uninstaller. If the backup is incomplete, removal is aborted. **No** launches the same verified, signed vendor uninstaller without creating a backup. **Cancel** makes no changes. Both removal paths re-run Deep Scan immediately before acting and require one unambiguous install directory plus a valid Authenticode signature and UltraViewer product metadata on `unins000.exe`.

After the vendor wizard completes successfully, use **Force Cleanup Leftovers** and confirm separately. This phase requires the remover to be started with administrator privileges under the same Windows account. It removes exact UltraViewer folders from that account's Roaming and Local AppData. Machine-wide ProgramData remains protected. It removes `UltraViewService` only when the live ImagePath resolves to the exact service binary inside the audited install directory and the binary passes Authenticode and ProductName checks. It removes the HKLM product key only when a live value references that same install path. If service verification fails, the service and Program Files folders are retained.

ProgramData, HKCU `UltraViewer_Desktop` settings, startup entries/shortcuts, Windows Error Reporting, unknown paths and other Windows user profiles remain protected. See [docs/ULTRAVIEWER-IDENTIFIERS.md](docs/ULTRAVIEWER-IDENTIFIERS.md) for the complete deletion gates.

## Safety

The Deep Scan remains read-only. Destructive actions are limited to the explicit uninstall and separately confirmed post-uninstall cleanup phases. Cleanup does not follow reparse points, remove unrelated startup entries, clear WER reports, or touch other Windows profiles. The cleanup implementation still requires validation against a real UltraViewer installation on supported Windows versions; test in a disposable VM or snapshot first.

## License

To be determined.
