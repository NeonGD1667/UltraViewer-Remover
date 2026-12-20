#pragma once

#include <string>

namespace uvr::core {

// Starts the signed UltraViewer uninstaller found inside the audited install
// directory. The application performs the actual uninstall interactively.
[[nodiscard]] bool launch_verified_uninstaller(
    const std::wstring& install_directory,
    std::string& error
);

} // namespace uvr::core
