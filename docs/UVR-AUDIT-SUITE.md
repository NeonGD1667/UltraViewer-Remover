# UVR Audit Suite – implementation status

This document tracks the staged implementation of the audit and cleanup workflow.

## Implemented in this branch

- Read-only Registry uninstall-entry inspection.
- Read-only Windows service inspection.
- Running-process inspection.
- Windows environment diagnostics (edition, display version, build, native architecture, elevation and Service Control Manager access).
- A bounded audit finding collection that uses C++26 `std::inplace_vector` when the active standard library advertises `__cpp_lib_inplace_vector >= 202406L`.
- A `std::vector` fallback for Clang + standard-library combinations that do not ship that C++26 facility yet.

## Planned follow-up

1. Convert string-only findings into typed detection records with evidence and confidence.
2. Add a read-only cleanup preview with per-item selection and protected/unknown states.
3. Upgrade audit history with structured records and JSON/CSV export.
4. Add backup/restore support and transactional cleanup operations.

## Safety boundary

Registry and service inspection remains read-only. This branch does not delete Registry keys or values, stop or delete services, or remove files.

A future cleanup implementation must require verified product ownership, an explicit user review and confirmation, a successful backup where applicable, and a revalidation immediately before each change. Unknown or shared resources must remain protected. Service state restoration must not be represented as guaranteed merely because configuration data was exported.
