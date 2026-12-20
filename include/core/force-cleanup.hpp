#pragma once

#include <string>

namespace uvr::core {

// Removes exact UltraViewer data folders from the current account's AppData
// and ProgramData. The service is removed only after its live ImagePath,
// Authenticode signature and ProductName match the audited install directory.
// The HKLM product key is removed only when a live value references that path.
// Ambiguous startup entries, user settings, WER reports and other profiles stay.
[[nodiscard]] bool force_cleanup_verified_traces(
    const std::string& audited_install_directory_utf8,
    std::string& details,
    std::string& error
);

} // namespace uvr::core
