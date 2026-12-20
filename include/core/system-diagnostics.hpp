#pragma once

#include <string>

namespace uvr::core {

struct DiagnosticsReport {
    bool administrator = false;
    bool service_manager_accessible = false;
    std::string details;
};

class SystemDiagnostics {
public:
    // Collects basic Windows environment information without modifying it.
    [[nodiscard]] static DiagnosticsReport run();
};

} // namespace uvr::core
