#include "main-window.h"
#include "core/system-audit.hpp"
#include "core/audit-history.hpp"
#include "core/system-diagnostics.hpp"
#include "core/uninstaller.hpp"
#include "core/cleanup-backup.hpp"

#include <algorithm>
#include <cstddef>
#include <vector>
#include <exception>
#include <optional>
#include <string>

int main()
{
    auto main_window = MainWindow::create();
    std::optional<uvr::core::AuditReport> latest_report;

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
            "Choose Backup, No or Cancel in the next prompt. Backup exports "
            "exact product Registry keys before launching the signed vendor "
            "uninstaller. No launches it without a backup. Cancel makes no changes.\n"
            "Unknown leftovers, user data and Windows diagnostic reports are "
            "not force-deleted.";

        main_window->set_audit_status(
            slint::SharedString("Cleanup preview — no changes made")
        );
        main_window->set_audit_details(slint::SharedString(preview));
        main_window->set_cleanup_dialog_visible(true);
    });

    main_window->on_backup_cleanup(
        [main_window, &latest_report, &resolve_install_directory]() {
            main_window->set_cleanup_dialog_visible(false);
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
                main_window->set_audit_status(
                    slint::SharedString("Backup saved — uninstaller launched")
                );
                main_window->set_audit_details(slint::SharedString(
                    "Registry backup saved to:\n" + backup_directory +
                    "\n\nThe verified, signed UltraViewer uninstaller was launched. "
                    "Complete or cancel its wizard. Run Deep Scan again afterwards "
                    "to inspect remaining traces. User data and uncertain system "
                    "entries are not force-deleted."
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
        [main_window, &latest_report, &resolve_install_directory]() {
            main_window->set_cleanup_dialog_visible(false);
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
                main_window->set_audit_status(
                    slint::SharedString("UltraViewer uninstaller launched")
                );
                main_window->set_audit_details(slint::SharedString(
                    "You chose to continue without a Registry backup. "
                    "The verified, signed UltraViewer uninstaller was launched. "
                    "Complete or cancel its wizard. Run Deep Scan again afterwards "
                    "to inspect remaining traces. Unknown Registry entries, "
                    "user data and system traces are not force-deleted."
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
