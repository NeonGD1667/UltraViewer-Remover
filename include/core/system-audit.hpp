
#pragma once

#include "core/cleanup-preview.hpp"

#include <string>
#include <vector>

namespace uvr::core {

struct AuditReport {
    bool found = false;
    std::string summary;
    std::string details;
    std::vector<CleanupCandidate> cleanup_candidates;
};

class SystemAudit {
public:
    [[nodiscard]]
    static AuditReport run();
};

}
