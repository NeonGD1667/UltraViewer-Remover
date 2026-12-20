#include "core/cleanup-preview.hpp"

#include <algorithm>
#include <utility>

namespace uvr::core {

std::size_t CleanupPreview::selected_count() const noexcept
{
    return static_cast<std::size_t>(std::count_if(
        candidates.begin(),
        candidates.end(),
        [](const CleanupCandidate& item) {
            return item.selected && item.identity_verified &&
                   item.risk != CleanupRisk::Protected;
        }
    ));
}

std::size_t CleanupPreview::protected_count() const noexcept
{
    return static_cast<std::size_t>(std::count_if(
        candidates.begin(),
        candidates.end(),
        [](const CleanupCandidate& item) {
            return item.risk == CleanupRisk::Protected ||
                   !item.identity_verified;
        }
    ));
}

bool CleanupPreview::can_execute() const noexcept
{
    // Execution is not enabled by this preview model. The cleanup executor
    // must add backup, revalidation, explicit confirmation and rollback first.
    return false;
}

CleanupPreview CleanupPreviewBuilder::build(
    std::vector<CleanupCandidate> candidates
)
{
    for (auto& candidate : candidates) {
        candidate.selected = false;

        if (!candidate.identity_verified) {
            candidate.risk = CleanupRisk::Protected;
        } else if (candidate.risk == CleanupRisk::Protected) {
            candidate.selected = false;
        }
    }

    return CleanupPreview{std::move(candidates)};
}

} // namespace uvr::core
