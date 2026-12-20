# UltraViewer Remover

A modern Windows utility built with C++26 and Slint.

## Features

- Read-only Deep Scan (product Registry keys, services, startup entries, user data, known install files, WER traces and processes)
- Three-option cleanup flow: Registry Backup + verified vendor uninstall, uninstall without backup, or Cancel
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
- Ninja
- Windows API

## Requirements

- Windows 10 or newer
- CMake 3.25+
- Ninja
- A C++26-capable compiler
- Git

## Build

The project supports Windows x86 (32-bit) and x64 (64-bit). Use a Visual Studio 2022 generator with the matching architecture.

```powershell
# x64
cmake -S . -B build-x64 -G "Visual Studio 17 2022" -A x64
cmake --build build-x64 --config Release

# x86
cmake -S . -B build-x86 -G "Visual Studio 17 2022" -A Win32
cmake --build build-x86 --config Release
```

GitHub Actions builds and tests both architectures independently.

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

The **Backup** option exports exact UltraViewer-related Registry keys to `%LOCALAPPDATA%\\UltraViewerRemover\\Backups` before launching the verified vendor uninstaller. If no matching key can be exported, removal is aborted. **No** launches the same verified, signed vendor uninstaller without creating a backup. **Cancel** makes no changes. Both removal paths re-run Deep Scan immediately before acting and require one unambiguous install directory plus a valid Authenticode signature and UltraViewer product metadata on `unins000.exe`. After the vendor wizard completes, run Deep Scan again to review remaining traces.

The tool does not force-delete user data, Windows Error Reporting data, ambiguous Registry entries, or system components based only on a matching name. The vendor uninstaller performs the main application removal.

## Safety

The current System Audit and Diagnostics implementations are read-only on both architectures. Registry and Windows Service matches are reported as protected cleanup candidates; they are not deleted.

It does not:
- Delete Registry entries
- Delete application files
- Terminate processes
- Disable Windows security features

Removal functionality will require explicit user confirmation
and additional safety checks.

## License

To be determined.
