# Deep Scan coverage

The Deep Scan is read-only. It reports candidate traces; it does not stop services,
delete files, modify Registry values, clear logs, or launch discovered commands.

## Current checks

- Uninstall registrations under the standard Windows Uninstall registry path,
  in both 32-bit and 64-bit views for HKLM and HKCU.
- Known product-related Registry paths:
  - `HKLM\Software\UltraViewer`
  - `HKCU\Software\VB and VBA Program Settings\UltraViewer_Desktop`
- Windows services whose exact service name is `UltraViewService`, or whose
  display name / configured binary path references UltraViewer.
- Exact `Run` and `RunOnce` registry locations under HKLM and HKCU, both views.
  Only matching value names are reported; command data is not printed or executed.
- Current user's Startup folder, matching item names only.
- Product-named `UltraViewer` folders under APPDATA, LOCALAPPDATA and PROGRAMDATA.
- A short allow-list of known executable/installer filenames inside install
  directories already discovered from matching uninstall registrations.
- Windows Error Reporting ReportArchive and ReportQueue folder names that
  reference UltraViewer.
- Running processes with UltraViewer in the executable name.

## Result handling

- **Found** means a name/path matched a known indicator. It is not proof of ownership.
- **Protected** means a candidate is visible for review but is not eligible for cleanup.
- **Unknown** means a location could not be inspected or the evidence was incomplete.
- No candidate is marked identity-verified by this scan.

User data and WER reports may contain personal information. The scanner deliberately
does not enumerate their contents or print Registry value data from product keys.
The startup scanner only checks exact Run/RunOnce locations and the current user's
Startup folder; it does not claim to cover every persistence mechanism.

## Known limitations

This is an indicator-based audit, not a forensic guarantee. It does not recursively
walk disks, inspect every scheduled task, enumerate every browser/plugin extension,
or inspect all possible service/driver/task persistence locations. Environment
variables are expanded for the current user only. Some locations may require
permissions that the current process does not have.

All removal actions remain gated behind independent ownership verification,
backup/restore support, immediate revalidation, and tests on supported Windows
architectures. A matching string alone must never authorize deletion.
