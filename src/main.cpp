#include "main-window.h"
#include "core/system-audit.hpp"
#include "core/audit-history.hpp"
#include "core/system-diagnostics.hpp"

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
                "Checking Registry, Services and running processes..."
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
            "CLEANUP PREVIEW — REVIEW ONLY\n"
            "==============================\n\n";

        if (latest_report->cleanup_candidates.empty()) {
            preview += "No Registry or service candidates were detected.\n";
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
    });

    main_window->run();

    return 0;
}
