#pragma once

#include "core/system-audit.hpp"

#include <string>

namespace uvr::core {

class AuditHistory {
public:
    // Appends a completed audit to %LOCALAPPDATA%\\UltraViewerRemover\\activity.log.
    // Returns false and fills error when the history cannot be written.
    [[nodiscard]]
    static bool append(const AuditReport& report, std::string& error);

    // Appends a cleanup decision/result to the human-readable activity log.
    [[nodiscard]]
    static bool append_action(
        const std::string& action,
        const std::string& result,
        std::string& error
    );

    [[nodiscard]]
    static std::string file_path();
    [[nodiscard]] static std::string json_file_path();
    [[nodiscard]] static std::string csv_file_path();
};

} // namespace uvr::core
