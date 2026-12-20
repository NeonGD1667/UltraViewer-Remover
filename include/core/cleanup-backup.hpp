#pragma once

#include "core/cleanup-preview.hpp"

#include <string>
#include <vector>

namespace uvr::core {

// Exports only exact UltraViewer-related Registry keys into a local backup.
// Returns false if no key could be exported; callers must abort removal.
[[nodiscard]] bool create_registry_backup(
    const std::vector<CleanupCandidate>& candidates,
    std::string& backup_directory,
    std::string& error
);

} // namespace uvr::core
