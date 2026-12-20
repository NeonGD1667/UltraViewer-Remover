#include "core/cleanup-preview.hpp"

#include <cassert>
#include <vector>

int main()
{
    using namespace uvr::core;

    CleanupCandidate unverified;
    unverified.kind = CleanupTargetKind::RegistryKey;
    unverified.display_name = "Possible UltraViewer entry";
    unverified.exact_target =
        "HKEY_CURRENT_USER\\Software\\Example";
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

    assert(preview.candidates.size() == 2);
    assert(preview.protected_count() == 1);
    assert(preview.selected_count() == 0);
    assert(!preview.candidates[0].selected);
    assert(preview.candidates[0].risk == CleanupRisk::Protected);
    assert(!preview.can_execute());

    return 0;
}
