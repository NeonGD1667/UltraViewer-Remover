# UltraViewer Remover

A modern Windows utility built with C++26 and Slint.

## Features

- Read-only system audit (Registry, services, processes and registered install locations)
- Cleanup preview with protected-by-default candidates
- Audit history in text, JSONL and CSV formats
- Windows system diagnostics
- Windows environment diagnostics (edition, build, architecture, elevation and SCM access)
- Bounded audit findings using C++26 `std::inplace_vector` when supported by the active standard library
- Windows Registry inspection
- Windows service inspection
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

```powershell
cmake -S . -B build -G Ninja
cmake --build build --config Release
```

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

## Safety

The current System Audit and Diagnostics implementations are read-only.

It does not:
- Delete Registry entries
- Delete application files
- Terminate processes
- Disable Windows security features

Removal functionality will require explicit user confirmation
and additional safety checks.

## License

To be determined.
