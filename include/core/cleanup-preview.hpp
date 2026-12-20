#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace uvr::core {

enum class CleanupTargetKind {
    File,
    RegistryValue,
    RegistryKey,
    WindowsService
};

enum class CleanupRisk {
    Low,
    ReviewRequired,
    Protected
};

struct CleanupCandidate {
    CleanupTargetKind kind = CleanupTargetKind::File;
    CleanupRisk risk = CleanupRisk::Protected;
    std::string display_name;
    std::string exact_target;
    std::string evidence;
    bool identity_verified = false;
    bool selected = false;
};

struct CleanupPreview {
    std::vector<CleanupCandidate> candidates;

    [[nodiscard]] std::size_t selected_count() const noexcept;
    [[nodiscard]] std::size_t protected_count() const noexcept;
    [[nodiscard]] bool can_execute() const noexcept;
};

// Candidate creation is deliberately separate from execution. New candidates
// are protected until product ownership has been verified by the scanner.
class CleanupPreviewBuilder {
public:
    [[nodiscard]] static CleanupPreview build(
        std::vector<CleanupCandidate> candidates
    );
};

} // namespace uvr::core
