#include "core/audit-collection.hpp"

int main()
{
    using namespace uvr::core;

    AuditFindingList findings;
    for (std::size_t i = 0; i < kMaxAuditFindings; ++i) {
        if (!append_finding(findings, "finding")) {
            return 1;
        }
    }

    if (findings.size() != kMaxAuditFindings) {
        return 2;
    }

    if (append_finding(findings, "overflow")) {
        return 3;
    }

    if (findings.size() != kMaxAuditFindings) {
        return 4;
    }

    return 0;
}
