#include "core/cleanup-preview.hpp"

#include <vector>

int main()
{
    using namespace uvr::core;

    CleanupCandidate unverified;
    unverified.kind = CleanupTargetKind::RegistryKey;
    unverified.display_name = "Possible UltraViewer entry";
    unverified.exact_target = "HKEY_CURRENT_USER\\Software\\Example";
    unverified.identity_verified = false;
    unverified.selected = true;

    CleanupCandidate verified_but_review_required;
    verified_but_review_required.kind = CleanupTargetKind::WindowsService;
    verified_but_review_required.display_name = "Verified service";
    verified_but_review_required.exact_target = "ExampleService";
    verified_but_review_required.identity_verified = true;
    verified_but_review_required.risk = CleanupRisk::ReviewRequired;
    verified_but_review_required.selected = true;

    auto preview = CleanupPreviewBuilder::build({
        unverified,
        verified_but_review_required
    });

    // Return codes are used instead of assert(): Release builds define
    // NDEBUG, which would otherwise compile every assertion away.
    if (preview.candidates.size() != 2) return 1;
    if (preview.protected_count() != 1) return 2;
    if (preview.selected_count() != 0) return 3;
    if (preview.candidates[0].selected) return 4;
    if (preview.candidates[0].risk != CleanupRisk::Protected) return 5;
    if (preview.can_execute()) return 6;

    return 0;
}
