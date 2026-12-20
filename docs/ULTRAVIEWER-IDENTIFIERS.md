# UltraViewer cleanup identifiers and evidence

This file records discovery evidence used by the read-only audit. Third-party uninstall inventories are useful corroboration, not a vendor guarantee that every version or installation uses the same identifiers.

## Observed identifiers

| Identifier | Evidence | Confidence / handling |
|---|---|---|
| `HKLM\\Software\\UltraViewer` | Reported in multiple UltraViewer uninstall inventories, including versions 6.1.0.4, 6.4.7 and 6.6.87. | Product-specific candidate. Keep protected until the live key is backed up and its values are correlated with the audited install. |
| `HKLM\\System\\CurrentControlSet\\Services\\UltraViewService` | Multiple inventories list this service and its `Description`, `DisplayName` and `ImagePath` values. | Exact service-name candidate only. Do not delete based on the name alone. |
| `UltraViewer_Service.exe` | Listed among installed files for UltraViewer 6.6.24 and 6.6.21. | Corroborating binary filename; require the service ImagePath to resolve inside the verified install directory and validate the binary itself. |
| Inno Setup uninstall entry ending `_is1` | Chocolatey package test snapshot for version 6.6.124 records the uninstall key, publisher `DucFabulous`, and install location. | Useful corroboration for uninstall registration; do not infer that every release uses the same GUID or registry view. |

## Sources

- Official UltraViewer support: uninstall through Windows' installed-app list and select UltraViewer: https://www.ultraviewer.net/en/faq.html
- Advanced Uninstaller inventory for UltraViewer 6.4.7: https://www.advanceduninstaller.com/UltraViewer-version-6_4_7-6b940087ef0ae3eff286e7e220655e5d-application.htm
- Advanced Uninstaller inventory for UltraViewer 6.6.26: https://www.advanceduninstaller.com/UltraViewer-version-6_6_26-cc31df290f556cd34efaf8c2d2b41873-application.htm
- Chocolatey package test registry snapshot for UltraViewer 6.6.124: https://gist.github.com/choco-bot/9d9f255327231755472f251efcfa5954

## Deletion gate

A future cleanup executor must re-audit immediately before acting and require all of the following:

1. The uninstall registration identifies UltraViewer and provides one unambiguous canonical install directory.
2. A service candidate has the exact service name `UltraViewService`.
3. The service's live `ImagePath` resolves to `UltraViewer_Service.exe` inside that canonical install directory (including correct parsing of quoted paths and arguments).
4. The service binary passes Authenticode verification and its version metadata identifies UltraViewer.
5. The exact registry target is exported successfully before deletion when Backup is selected. Backup failure aborts the entire operation.
6. The service is stopped and deletion is requested only after the checks above; failure leaves the registry untouched.
7. The product key is removed only when its live values independently correlate with the same install directory. Never delete broad parent keys, generic Windows keys, or unrelated uninstall entries.
8. Every attempted action and its result is written to the local activity log.

The current build intentionally does **not** delete Registry keys or services. The public evidence above is not strong enough to safely assume ownership on an arbitrary machine, and the backup/restore path has not yet been implemented and tested.
