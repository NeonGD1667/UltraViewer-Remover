
#include "main-window.h"
#include "core/system-audit.hpp"

#include <slint.h>

#include <exception>
#include <string>
#include <thread>

int main()
{
    auto main_window = MainWindow::create();

    main_window->on_start_audit([weak = main_window.as_weak()]() {
        auto window = weak.lock();

        if (!window) {
            return;
        }

        window->set_audit_running(true);
        window->set_audit_status(
            slint::SharedString("Scanning system...")
        );

        window->set_audit_details(
            slint::SharedString(
                "Checking Registry entries and running processes..."
            )
        );

        std::thread([weak]() {
            uvr::core::AuditReport report;

            try {
                report = uvr::core::SystemAudit::run();
            } catch (const std::exception& exception) {
                report.summary = "Audit failed";
                report.details =
                    std::string("Error: ") + exception.what();
            } catch (...) {
                report.summary = "Audit failed";
                report.details =
                    "An unknown error occurred during the audit.";
            }

            slint::invoke_from_event_loop(
                [weak, report = std::move(report)]() mutable {
                    auto window = weak.lock();

                    if (!window) {
                        return;
                    }

                    window->set_audit_status(
                        slint::SharedString(report.summary)
                    );

                    window->set_audit_details(
                        slint::SharedString(report.details)
                    );

                    window->set_audit_running(false);
                }
            );
        }).detach();
    });

    main_window->run();

    return 0;
}
