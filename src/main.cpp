#include "main-window.h"
#include "core/system-audit.hpp"
#include "core/audit-history.hpp"
#include "core/system-diagnostics.hpp"
#include "core/uninstaller.hpp"
#include "core/cleanup-backup.hpp"
#include "core/force-cleanup.hpp"

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <vector>
#include <exception>
#include <optional>
#include <string>

namespace {

bool is_process_elevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elevation{};
    DWORD returned = 0;
    const BOOL queried = GetTokenInformation(
        token, TokenElevation, &elevation, sizeof(elevation), &returned);
    CloseHandle(token);
    return queried && elevation.TokenIsElevated != 0;
}

} // namespace

int main()
{
    auto main_window = MainWindow::create();
    std::optional<uvr::core::AuditReport> latest_report;
    bool uninstaller_was_launched = false;
    std::string verified_install_directory;

    auto resolve_install_directory = [&latest_report](std::string& error)
        -> std::optional<std::string> {
        if (!latest_report.has_value()) {
            error = "Run a Deep Scan before starting removal.";
            return std::nullopt;
        }

        std::vector<std::string> directories;
        for (const auto& candidate : latest_report->cleanup_candidates) {
            if (candidate.kind != uvr::core::CleanupTargetKind::File ||
                candidate.exact_target.empty() ||
                candidate.evidence.rfind(
                    "Path came from a matching uninstall entry", 0) != 0) {
                continue;
            }
            if (std::find(directories.begin(), directories.end(),
                          candidate.exact_target) == directories.end()) {
                directories.push_back(candidate.exact_target);
            }
        }

        if (directories.size() != 1) {
            error = directories.empty()
                ? "No registered UltraViewer installation directory was found."
                : "Multiple installation directories were found. Removal is blocked "
                  "to avoid choosing the wrong installation.";
            return std::nullopt;
        }
        return directories.front();
    };

    main_window->on_start_audit([main_window, &latest_report]() {
        main_window->set_audit_running(true);
        main_window->set_audit_status(
            slint::SharedString("Scanning system...")
        );
        main_window->set_audit_details(
            slint::SharedString(
                "Deep scanning Registry, services, startup entries, user data, known install files and Windows error reports..."
            )
        );

        try {
            const auto report = uvr::core::SystemAudit::run();
            latest_report = report;
            main_window->set_audit_has_results(true);

            std::string history_error;
            const bool history_saved =
                uvr::core::AuditHistory::append(report, history_error);

            const auto diagnostics = uvr::core::SystemDiagnostics::run();

            std::string details = diagnostics.details;
            details += "\n\n";
            details += report.details;

            if (history_saved) {
                details += "\n\nActivity log: ";
                details += uvr::core::AuditHistory::file_path();
                details += "\nJSONL export: ";
                details += uvr::core::AuditHistory::json_file_path();
                details += "\nCSV export: ";
                details += uvr::core::AuditHistory::csv_file_path();
            } else {
                details += "\n\nActivity log could not be saved: ";
                details += history_error;
            }

            main_window->set_audit_status(
                slint::SharedString(report.summary)
            );

            main_window->set_audit_details(
                slint::SharedString(details)
            );
        }
        catch (const std::exception& exception) {
            main_window->set_audit_status(
                slint::SharedString("Audit failed")
            );

            main_window->set_audit_details(
                slint::SharedString(
                    std::string("Error: ") + exception.what()
                )
            );
        }
        catch (...) {
            main_window->set_audit_status(
                slint::SharedString("Audit failed")
            );

            main_window->set_audit_details(
                slint::SharedString(
                    "An unknown error occurred."
                )
            );
        }

        main_window->set_audit_running(false);
    });


    main_window->on_show_cleanup_preview([main_window, &latest_report]() {
        if (!latest_report.has_value()) {
            main_window->set_audit_status(
                slint::SharedString("Run an audit first")
            );
            return;
        }

        std::string preview =
            "DEEP SCAN CLEANUP PREVIEW — REVIEW ONLY\n"
            "==============================\n\n";

        if (latest_report->cleanup_candidates.empty()) {
            preview += "No cleanup candidates were detected.\n";
        }

        for (const auto& candidate : latest_report->cleanup_candidates) {
            switch (candidate.kind) {
            case uvr::core::CleanupTargetKind::RegistryKey:
            case uvr::core::CleanupTargetKind::RegistryValue:
                preview += "[REGISTRY]\n";
                break;
            case uvr::core::CleanupTargetKind::WindowsService:
                preview += "[WINDOWS SERVICE]\n";
                break;
            case uvr::core::CleanupTargetKind::File:
                preview += "[FILE SYSTEM]\n";
                break;
            }
            preview += "Name: " + candidate.display_name + "\n";
            preview += "Target: " + candidate.exact_target + "\n";
            preview += "Evidence: " + candidate.evidence + "\n";
            preview += "Status: PROTECTED — ownership not verified\n\n";
        }

        preview +=
            "Choose Backup, No or Cancel in the next prompt. Backup exports exact "
            "product Registry keys and copies exact UltraViewer data folders before "
            "launching the signed vendor uninstaller. No skips backup. Cancel makes "
            "no changes. After the vendor wizard closes, use Force Cleanup Leftovers.";

        main_window->set_audit_status(
            slint::SharedString("Cleanup preview — no changes made")
        );
        main_window->set_audit_details(slint::SharedString(preview));
        main_window->set_cleanup_dialog_visible(true);
    });

    main_window->on_backup_cleanup(
        [main_window, &latest_report, &resolve_install_directory, &verified_install_directory]() {
            main_window->set_cleanup_dialog_visible(false);
            if (!is_process_elevated()) {
                main_window->set_audit_status(slint::SharedString("Administrator privileges required"));
                main_window->set_audit_details(slint::SharedString(
                    "Close UltraViewer Remover, relaunch it with Run as administrator under the same Windows account, then run Deep Scan again. No changes were made."
                ));
                return;
            }
            // Re-run the audit immediately before backup/removal so the install
            // path is not trusted solely from an earlier scan.
            latest_report = uvr::core::SystemAudit::run();
            std::string error;
            const auto install_directory = resolve_install_directory(error);
            if (!install_directory.has_value()) {
                main_window->set_audit_status(
                    slint::SharedString("Removal blocked")
                );
                main_window->set_audit_details(
                    slint::SharedString(error + "\nNo changes were made.")
                );
                return;
            }

            std::string backup_directory;
            if (!uvr::core::create_registry_backup(
                    latest_report->cleanup_candidates,
                    backup_directory, error)) {
                std::string log_error;
                uvr::core::AuditHistory::append_action(
                    "Backup + uninstall", "Backup failed; removal aborted: " + error,
                    log_error
                );
                main_window->set_audit_status(
                    slint::SharedString("Backup failed — removal aborted")
                );
                main_window->set_audit_details(
                    slint::SharedString(error + "\nNothing was removed.")
                );
                return;
            }

            if (uvr::core::launch_verified_uninstaller(
                    *install_directory, error)) {
                std::string log_error;
                uvr::core::AuditHistory::append_action(
                    "Backup + uninstall",
                    "Registry backup saved to " + backup_directory +
                        "; verified vendor uninstaller launched.",
                    log_error
                );
                uninstaller_was_launched = true;
                verified_install_directory = *install_directory;
                main_window->set_force_cleanup_available(true);
                main_window->set_audit_status(
                    slint::SharedString("Backup saved — uninstaller launched")
                );
                main_window->set_audit_details(slint::SharedString(
                    "Registry and product-data backup saved to:\n" + backup_directory +
                    "\n\nThe verified, signed UltraViewer uninstaller was launched. "
                    "After its wizard fully closes, use Force Cleanup Leftovers."
                ));
            } else {
                std::string log_error;
                uvr::core::AuditHistory::append_action(
                    "Backup + uninstall",
                    "Uninstaller launch blocked after Registry backup: " + error,
                    log_error
                );
                main_window->set_audit_status(
                    slint::SharedString("Uninstaller launch blocked")
                );
                main_window->set_audit_details(slint::SharedString(
                    error + "\nRegistry backup was retained at:\n" +
                    backup_directory + "\nNo removal was started."
                ));
            }
        }
    );

    main_window->on_skip_backup_cleanup(
        [main_window, &latest_report, &resolve_install_directory, &verified_install_directory]() {
            main_window->set_cleanup_dialog_visible(false);
            if (!is_process_elevated()) {
                main_window->set_audit_status(slint::SharedString("Administrator privileges required"));
                main_window->set_audit_details(slint::SharedString(
                    "Close UltraViewer Remover, relaunch it with Run as administrator under the same Windows account, then run Deep Scan again. No changes were made."
                ));
                return;
            }
            // Revalidate the installation immediately before starting removal.
            latest_report = uvr::core::SystemAudit::run();
            std::string error;
            const auto install_directory = resolve_install_directory(error);
            if (!install_directory.has_value()) {
                main_window->set_audit_status(
                    slint::SharedString("Removal blocked")
                );
                main_window->set_audit_details(
                    slint::SharedString(error + "\nNo changes were made.")
                );
                return;
            }

            if (uvr::core::launch_verified_uninstaller(
                    *install_directory, error)) {
                std::string log_error;
                uvr::core::AuditHistory::append_action(
                    "Uninstall without backup",
                    "Verified vendor uninstaller launched; user chose to skip backup.",
                    log_error
                );
                uninstaller_was_launched = true;
                verified_install_directory = *install_directory;
                main_window->set_force_cleanup_available(true);
                main_window->set_audit_status(
                    slint::SharedString("UltraViewer uninstaller launched")
                );
                main_window->set_audit_details(slint::SharedString(
                    "You chose to continue without a Registry backup. "
                    "The verified, signed UltraViewer uninstaller was launched. "
                    "Finish the vendor wizard successfully. If you cancel or it fails, do not use "
                    "Force Cleanup Leftovers to remove exact allow-listed remnants."
                ));
            } else {
                std::string log_error;
                uvr::core::AuditHistory::append_action(
                    "Uninstall without backup",
                    "Uninstaller launch blocked: " + error,
                    log_error
                );
                main_window->set_audit_status(
                    slint::SharedString("Removal blocked — verification failed")
                );
                main_window->set_audit_details(
                    slint::SharedString(error + "\nNo changes were made.")
                );
            }
        }
    );


    main_window->on_request_force_cleanup(
        [main_window, &uninstaller_was_launched, &latest_report]() {
            if (!uninstaller_was_launched) {
                main_window->set_audit_status(
                    slint::SharedString("Launch the vendor uninstaller first")
                );
                main_window->set_audit_details(slint::SharedString(
                    "Start the verified UltraViewer uninstaller, finish its wizard, "
                    "then return here and choose Force Cleanup Leftovers."
                ));
                return;
            }
            try {
                latest_report = uvr::core::SystemAudit::run();
                main_window->set_audit_status(
                    slint::SharedString("Post-uninstall scan ready")
                );
                main_window->set_audit_details(slint::SharedString(
                    "A fresh audit was completed. Review the warning in the "
                    "Force Cleanup confirmation before proceeding."
                ));
                main_window->set_force_cleanup_dialog_visible(true);
            } catch (...) {
                main_window->set_audit_status(
                    slint::SharedString("Post-uninstall scan failed")
                );
                main_window->set_audit_details(slint::SharedString(
                    "Cleanup was not started. Run Deep Scan again and retry."
                ));
            }
        }
    );

    main_window->on_confirm_force_cleanup(
        [main_window, &latest_report, &uninstaller_was_launched, &verified_install_directory]() {
            main_window->set_force_cleanup_dialog_visible(false);
            if (!uninstaller_was_launched) return;
            std::string details;
            std::string error;
            if (!uvr::core::force_cleanup_verified_traces(
                    verified_install_directory, details, error)) {
                std::string log_error;
                uvr::core::AuditHistory::append_action(
                    "Force cleanup", "Cleanup stopped: " + error, log_error
                );
                main_window->set_audit_status(
                    slint::SharedString("Force cleanup incomplete")
                );
                main_window->set_audit_details(
                    slint::SharedString(error + "\\n" + details)
                );
                return;
            }

            std::string log_error;
            uvr::core::AuditHistory::append_action(
                "Force cleanup", details, log_error
            );
            uninstaller_was_launched = false;
            verified_install_directory.clear();
            main_window->set_force_cleanup_available(false);
            try {
                latest_report = uvr::core::SystemAudit::run();
                details += "\\n\\nPost-cleanup audit:\\n";
                details += latest_report->summary;
                details += "\\n";
                details += latest_report->details;
            } catch (...) {
                details += "\\n\\nPost-cleanup audit could not be completed.";
            }
            main_window->set_audit_status(
                slint::SharedString("Force cleanup finished — review retained items")
            );
            main_window->set_audit_details(slint::SharedString(details));
        }
    );

    main_window->on_cancel_force_cleanup([main_window]() {
        main_window->set_force_cleanup_dialog_visible(false);
        main_window->set_audit_status(
            slint::SharedString("Force cleanup cancelled")
        );
        main_window->set_audit_details(slint::SharedString(
            "No post-uninstall cleanup was performed."
        ));
    });

    main_window->on_cancel_cleanup([main_window]() {
        std::string log_error;
        uvr::core::AuditHistory::append_action(
            "Cleanup", "Cancelled by user; no changes made.", log_error
        );
        main_window->set_cleanup_dialog_visible(false);
        main_window->set_audit_status(
            slint::SharedString("Cleanup cancelled — no changes made")
        );
        main_window->set_audit_details(
            slint::SharedString("The cleanup operation was cancelled. "
                                "No backup or system changes were made.")
        );
    });

    main_window->run();

    return 0;
}
