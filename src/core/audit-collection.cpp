#include "core/audit-collection.hpp"

#include <utility>

namespace uvr::core {

bool append_finding(
    AuditFindingList& findings,
    std::string finding
)
{
    if (findings.size() >= kMaxAuditFindings) {
        return false;
    }

    findings.push_back(std::move(finding));
    return true;
}

} // namespace uvr::core
