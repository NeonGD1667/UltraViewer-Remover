#pragma once

#include <cstddef>
#include <string>
#include <version>
#include <vector>

#if __has_include(<inplace_vector>)
#  include <inplace_vector>
#endif

namespace uvr::core {

inline constexpr std::size_t kMaxAuditFindings = 256;

#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
using AuditFindingList =
    std::inplace_vector<std::string, kMaxAuditFindings>;
inline constexpr bool kUsesStdInplaceVector = true;
#else
// Keep the project buildable with Clang toolchains whose standard library
// has not implemented the C++26 inplace_vector facility yet.
using AuditFindingList = std::vector<std::string>;
inline constexpr bool kUsesStdInplaceVector = false;
#endif

// Returns false when the bounded audit result list is full.
bool append_finding(
    AuditFindingList& findings,
    std::string finding
);

} // namespace uvr::core
