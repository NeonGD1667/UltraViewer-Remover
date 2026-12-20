# UVR Audit Suite – implementation status

## Implemented

- Read-only Registry uninstall-entry inspection in 32-bit and 64-bit views.
- Read-only Windows service inspection.
- Running-process inspection.
- Read-only inspection of registered install locations.
- Windows diagnostics: Windows edition/version/build, native architecture, elevation and Service Control Manager access.
- C++26 `std::inplace_vector` audit collection when the active standard library advertises `__cpp_lib_inplace_vector >= 202406L`, with a fallback for toolchains that do not ship it.
- Typed cleanup-preview candidates for Registry keys, services and registered install directories.
- Dashboard action to review the cleanup preview.
- Audit history in human-readable log, JSONL and CSV formats.
- A safety test for protected preview defaults.
- CI triggers for pushes and pull requests.

## Intentionally disabled

The cleanup preview is review-only. All candidates default to unselected and unverified targets are marked Protected. The executor currently reports zero executable cleanup actions.

Registry, service and file deletion are not enabled yet. Before enabling them, implement and test:
1. Exact product ownership verification (not a name substring alone).
2. Resource-specific backup and tested restore.
3. Per-target user selection and final confirmation.
4. Revalidation immediately before each mutation.
5. Audit records for success, failure and skipped actions.

Service configuration snapshots must not be described as full restoration of service runtime state.
