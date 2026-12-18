
#pragma once

#include <string>

namespace uvr::core {

struct AuditReport {
    bool found = false;
    std::string summary;
    std::string details;
};

class SystemAudit {
public:
    [[nodiscard]]
    static AuditReport run();
};

}
