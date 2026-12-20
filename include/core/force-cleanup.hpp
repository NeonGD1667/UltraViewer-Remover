#pragma once

#include <string>

namespace uvr::core {

// Removes only exact, allow-listed UltraViewer locations for the current
// Windows account and exact product Registry keys. Ambiguous persistence
// entries, services and Windows Error Reporting are intentionally retained.
[[nodiscard]] bool force_cleanup_verified_traces(std::string& details,
                                                  std::string& error);

} // namespace uvr::core
