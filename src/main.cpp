#include "main-window.h"
#include "core/system-audit.hpp"
#include "core/audit-history.hpp"
#include "core/system-diagnostics.hpp"

#include <exception>
#include <string>

int main()
{
    auto main_window = MainWindow::create();

    main_window->on_start_audit([main_window]() {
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

            std::string history_error;
            const bool history_saved =
                uvr::core::AuditHistory::append(report, history_error);

            const auto diagnostics = uvr::core::SystemDiagnostics::run();

            std::string details = diagnostics.details;
            details += "\n\n";
            details += report.details;

            if (history_saved) {
                details += "\n\nActivity log saved to:\n";
                details += uvr::core::AuditHistory::file_path();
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

    main_window->run();

    return 0;
}
