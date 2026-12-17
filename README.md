#UltraViewer Remover

A modern Windows utility to audit and safely remove UltraViewer.

Built with C++26, Slint UI, and Clang, featuring a modern desktop interface and automated builds with GitHub Actions.

«[!WARNING]
This project is under active development. Features, compatibility, and behavior may change.»

Features

- System Audit — Inspect UltraViewer-related installation and configuration.
- Process Detection — Check for running UltraViewer processes.
- Service Detection — Inspect related Windows services.
- Startup Inspection — Check for related startup entries.
- Safe Uninstallation — Use the official uninstall mechanism where available.
- Verification — Recheck detected components after uninstallation.
- Activity Logs — Keep a record of audit and removal operations.
- Modern UI — Desktop interface powered by Slint.

Tech Stack

Component| Technology
Language| C++26
UI Framework| Slint
Compiler| Clang / clang-cl
Build System| CMake
Build Generator| Ninja
JSON| nlohmann/json
CI/CD| GitHub Actions
Platform API| Windows SDK / Win32 API

Platform Support

Platform| Target
Windows 10 x86| Planned
Windows 10 x64| Planned

Compatibility will be verified through actual builds and testing.

Project Structure

UltraViewer-Remover/
├── .github/
│   └── workflows/
│       └── build.yml
├── assets/
├── cmake/
├── ui/
│   ├── main-window.slint
│   └── components/
├── include/
├── src/
│   ├── app/
│   ├── core/
│   ├── scanner/
│   ├── remover/
│   └── utils/
├── tests/
├── CMakeLists.txt
└── README.md

Build Requirements

- Windows 10 or later
- CMake
- Ninja
- Clang / clang-cl
- Visual Studio Build Tools and Windows SDK
- C++26-compatible compiler and standard library

Build

git clone https://github.com/NeonGD1667/UltraViewer-Remover.git
cd UltraViewer-Remover

cmake -S . -B build -G Ninja
cmake --build build --config Release

Additional dependency and toolchain configuration may be required as development progresses.

Safety

UltraViewer Remover is designed with safety in mind:

- Audit operations should not modify the system.
- Removal operations require explicit user confirmation.
- Prefer official uninstall mechanisms.
- Do not indiscriminately delete registry entries or system files.
- Do not disable Windows security features.
- Record relevant operations in application logs.

A successful uninstall does not guarantee that every possible form of remote access has been removed. Other remote-access software and Windows management tools may exist independently.

Development Status

Currently: Planning and initial development.

- [ ] Project foundation
- [ ] Slint UI integration
- [ ] System audit modules
- [ ] Safe uninstallation
- [ ] Post-removal verification
- [ ] Logging system
- [ ] GitHub Actions CI
- [ ] Windows x86/x64 testing

License

License: To be determined.

---

Developed by "NeonGD1667" (https://github.com/NeonGD1667)