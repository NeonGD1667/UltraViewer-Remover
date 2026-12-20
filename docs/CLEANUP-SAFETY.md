# Cleanup safety contract

The cleanup workflow is intentionally split into preview and execution.

## Preview

Every candidate must include an exact target and evidence. Candidates are
unselected by default. A candidate with unverified ownership is always marked
Protected and cannot be selected.

## Required executor gates

A future executor must not perform an operation unless all of the following
hold:

1. The target's product ownership has been verified using more than a name
   substring (for example, canonical path plus publisher/signature or known
   product metadata).
2. The user explicitly selected the exact target in the preview.
3. The target is re-opened and revalidated immediately before modification.
4. A backup appropriate to that resource type completed successfully.
5. The user explicitly confirmed the final operation.
6. The operation and its result are recorded in the audit history.

Unknown, shared, system-owned, or changed targets must be skipped.

## Registry

Do not delete a parent key when it may contain unrelated values or subkeys.
Back up the exact selected key/value and preserve value types and raw data.
Restoration must be tested before enabling deletion.

## Services

A service configuration snapshot is not a complete backup of service runtime
state. Do not promise that a service can always be restored to its prior state.
Do not delete a service whose binary path, publisher, or product ownership is
ambiguous.

## Current implementation boundary

This repository currently performs read-only detection and diagnostics. The
Backup First confirmation UI exposes Backup, No — continue, and Cancel. The
first two choices are deliberately fail-closed: all candidates currently have
unverified ownership, so neither choice creates a backup nor removes anything.
Cancel simply closes the confirmation. Destructive Registry/service/file
operations remain disabled until product identity verification, resource-type
backups, restore tests, and immediate pre-operation revalidation are implemented.
