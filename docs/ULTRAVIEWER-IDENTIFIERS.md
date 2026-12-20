# UltraViewer cleanup identifiers and evidence

This file records discovery evidence used by the read-only audit and the strict deletion gates used by the post-uninstall cleanup. Third-party uninstall inventories are corroboration, not a vendor guarantee that every release uses identical identifiers.

## Observed identifiers

| Identifier | Evidence | Handling |
|---|---|---|
| `HKLM\\Software\\UltraViewer` | Reported in multiple UltraViewer uninstall inventories, including versions 6.1.0.4, 6.4.7 and 6.6.87. | Candidate only. The live key is removed only when a string value references the exact install directory captured by the pre-uninstall audit. |
| `HKLM\\System\\CurrentControlSet\\Services\\UltraViewService` | Multiple inventories list this service and its `Description`, `DisplayName` and `ImagePath` values. | Exact service name is necessary but not sufficient. Live ImagePath and binary identity must pass all checks below. |
| `UltraViewer_Service.exe` | Listed among installed files for UltraViewer 6.6.24 and 6.6.21. | Must be the exact filename, inside the audited install directory, with a valid Authenticode signature and ProductName metadata containing UltraViewer. |
| Inno Setup uninstall entry ending `_is1` | Chocolatey package test snapshot for version 6.6.124 records the uninstall key, publisher `DucFabulous`, and install location. | Corroboration only; no universal GUID or registry view is assumed. |

## Sources

- Official UltraViewer support: uninstall through Windows' installed-app list and select UltraViewer: https://www.ultraviewer.net/en/faq.html
- Advanced Uninstaller inventory for UltraViewer 6.4.7: https://www.advanceduninstaller.com/UltraViewer-version-6_4_7-6b940087ef0ae3eff286e7e220655e5d-application.htm
- Advanced Uninstaller inventory for UltraViewer 6.6.26: https://www.advanceduninstaller.com/UltraViewer-version-6_6_26-cc31df290f556cd34efaf8c2d2b41873-application.htm
- Chocolatey package test registry snapshot for UltraViewer 6.6.124: https://gist.github.com/choco-bot/9d9f255327231755472f251efcfa5954

## Implemented post-uninstall cleanup gates

1. The original uninstall registration must provide one unambiguous install directory. That exact path is retained in memory for the post-uninstall phase.
2. Cleanup is blocked unless the remover is elevated under the same Windows account. It is also blocked while UltraViewer, its service binary, or its vendor uninstaller process is running, or while the main application/uninstaller files remain.
3. The exact `UltraViewService` service is considered for deletion only when its live ImagePath parses to `UltraViewer_Service.exe` inside the audited install directory, and that binary passes Authenticode verification and ProductName metadata validation.
4. The service must be stopped before `DeleteService` is requested. If any check, stop, or deletion fails, the service and Program Files installation folders are retained.
5. The HKLM `Software\\UltraViewer` key is removed only when a live string value references the audited install directory. The remover never deletes broad parent keys or arbitrary uninstall registrations.
6. Exact `UltraViewer` directories under the current process account's Roaming AppData and Local AppData, plus standard Program Files roots, are the only filesystem roots considered. Machine-wide ProgramData is retained because it is outside the confirmed per-user data deletion scope. Reparse points are not traversed. The current account's AppData is the only user profile touched.
7. ProgramData, HKCU `UltraViewer_Desktop` settings, startup Run/RunOnce values and shortcuts, Windows Error Reporting, unknown paths and other Windows user profiles are retained because their live ownership cannot yet be proven safely.
8. Every attempted cleanup is recorded in the local activity log. The app runs a new audit after cleanup so retained traces can be reviewed.

**Backup** exports exact product Registry keys and copies the exact product-named data folders before launching the verified vendor uninstaller. If the backup fails or is incomplete, removal is aborted. **No** skips backup and launches the same verified vendor uninstaller. **Cancel** makes no changes. The vendor uninstaller performs the main application removal; Force Cleanup is a separate, explicitly confirmed post-uninstall phase.

The cleanup has not yet been validated against a real UltraViewer installation on both Windows architectures. Test only in a disposable Windows VM or snapshot until CI and manual verification pass. Windows Error Reporting and ambiguous persistence entries are intentionally preserved.
