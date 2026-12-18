
# UltraViewer Remover

A modern Windows utility built with C++26 and Slint.

## Features

- Read-only system audit
- Windows Registry inspection
- Running process inspection
- Modern desktop UI
- Asynchronous audit execution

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

## Project Structure

```text
include/core/       Core interfaces
src/core/           Core implementations
src/ui/             Slint UI
src/main.cpp        Application entry point
```

## Safety

The current System Audit implementation is read-only.

It does not:
- Delete Registry entries
- Delete application files
- Terminate processes
- Disable Windows security features

Removal functionality will require explicit user confirmation
and additional safety checks.

## License

To be determined.
