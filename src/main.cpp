#include "main-window.h"
#include "core/system-audit.hpp"
#include "core/audit-history.hpp"
#include "core/system-diagnostics.hpp"
#include "core/uninstaller.hpp"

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
            "No changes can be made from this preview.\n"
            "All cleanup actions remain disabled until verified identity, "
            "backup, revalidation and restore testing are implemented.";

        main_window->set_audit_status(
            slint::SharedString("Cleanup preview — no changes made")
        );
        main_window->set_audit_details(slint::SharedString(preview));
        main_window->set_cleanup_dialog_visible(true);
    });

    main_window->on_backup_cleanup([main_window, &latest_report]() {
        main_window->set_cleanup_dialog_visible(false);

        std::size_t eligible = 0;
        if (latest_report.has_value()) {
            for (const auto& candidate : latest_report->cleanup_candidates) {
                if (candidate.identity_verified &&
                    candidate.risk != uvr::core::CleanupRisk::Protected) {
                    ++eligible;
                }
            }
        }

        // The current scanner intentionally marks every candidate unverified.
        // Never create a partial backup or proceed to deletion for such targets.
        const std::string message =
            eligible == 0
                ? "BACKUP FIRST — ABORTED\n\n"
                  "No target has independently verified UltraViewer ownership. "
                  "No backup was created and nothing was removed. "
                  "Targets remain protected until verification and restore "
                  "support are implemented."
                : "Backup operation is not available for this build. "
                  "No changes were made.";

        main_window->set_audit_status(
            slint::SharedString("Backup unavailable — targets protected")
        );
        main_window->set_audit_details(slint::SharedString(message));
    });

    main_window->on_skip_backup_cleanup([main_window, &latest_report]() {
        main_window->set_cleanup_dialog_visible(false);

        if (!latest_report.has_value()) {
            main_window->set_audit_status(
                slint::SharedString("Run an audit first")
            );
            return;
        }

        // The executor accepts only the audited install directory and
        // independently validates its canonical path, signature and metadata.
        std::vector<std::string> install_directories;
        for (const auto& candidate : latest_report->cleanup_candidates) {
            if (candidate.kind != uvr::core::CleanupTargetKind::File ||
                candidate.exact_target.empty()) {
                continue;
            }
            if (std::find(install_directories.begin(),
                          install_directories.end(),
                          candidate.exact_target) == install_directories.end()) {
                install_directories.push_back(candidate.exact_target);
            }
        }

        if (install_directories.size() != 1) {
            main_window->set_audit_status(
                slint::SharedString("Removal not started — ambiguous install path")
            );
            main_window->set_audit_details(slint::SharedString(
                install_directories.empty()
                    ? "No registered UltraViewer installation directory was found. "
                      "No files, Registry keys or services were changed."
                    : "More than one distinct UltraViewer installation directory "
                      "was found. Review each installation separately. Nothing "
                      "was changed."
            ));
            return;
        }

        std::string error;
        if (uvr::core::launch_verified_uninstaller(
                install_directories.front(), error)) {
            main_window->set_audit_status(
                slint::SharedString("UltraViewer uninstaller launched")
            );
            main_window->set_audit_details(slint::SharedString(
                "The signed UltraViewer uninstaller was launched with Windows "
                "elevation. Complete or cancel its own wizard. Run another audit "
                "afterwards to verify the result. This tool does not force-delete "
                "leftover files or unrelated Registry data."
            ));
        } else {
            main_window->set_audit_status(
                slint::SharedString("Removal blocked — verification failed")
            );
            main_window->set_audit_details(
                slint::SharedString(error + "\nNo changes were made.")
            );
        }
    });

    main_window->on_cancel_cleanup([main_window]() {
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
