
#include "core/system-audit.hpp"
#include "core/audit-collection.hpp"
#include "core/cleanup-preview.hpp"

#include <windows.h>
#include <winsvc.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstddef>
#include <cwctype>
#include <filesystem>
#include <iterator>
#include <system_error>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace uvr::core {

namespace {

constexpr wchar_t kUninstallPath[] =
    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall";

bool equals_case_insensitive(const std::wstring& left, const std::wstring& right)
{
    if (left.size() != right.size()) return false;
    for (std::size_t i = 0; i < left.size(); ++i) {
        if (std::towlower(left[i]) != std::towlower(right[i])) return false;
    }
    return true;
}

bool contains_ultraviewer(const std::wstring& value)
{
    std::wstring normalized = value;

    std::transform(
        normalized.begin(),
        normalized.end(),
        normalized.begin(),
        [](wchar_t ch) {
            return static_cast<wchar_t>(std::towlower(ch));
        }
    );

    return normalized.find(L"ultraviewer") != std::wstring::npos;
}

std::string to_utf8(const std::wstring& value)
{
    if (value.empty()) {
        return {};
    }

    const int required = WideCharToMultiByte(
        CP_UTF8,
        0,
        value.c_str(),
        -1,
        nullptr,
        0,
        nullptr,
        nullptr
    );

    if (required <= 0) {
        return {};
    }

    std::string result(
        static_cast<std::size_t>(required),
        '\0'
    );

    const int converted = WideCharToMultiByte(
        CP_UTF8,
        0,
        value.c_str(),
        -1,
        result.data(),
        required,
        nullptr,
        nullptr
    );

    if (converted <= 0) {
        return {};
    }

    result.resize(static_cast<std::size_t>(converted - 1));
    return result;
}

std::wstring read_registry_string(
    HKEY key,
    const wchar_t* value_name
)
{
    DWORD type = 0;
    DWORD size = 0;

    const LONG query = RegQueryValueExW(
        key,
        value_name,
        nullptr,
        &type,
        nullptr,
        &size
    );

    if (query != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ) ||
        size < sizeof(wchar_t) ||
        size > 1024u * 1024u) {
        return {};
    }

    std::vector<wchar_t> buffer(
        size / sizeof(wchar_t) + 1,
        L'\0'
    );

    const LONG read = RegQueryValueExW(
        key,
        value_name,
        nullptr,
        &type,
        reinterpret_cast<BYTE*>(buffer.data()),
        &size
    );

    if (read != ERROR_SUCCESS) {
        return {};
    }

    buffer.back() = L'\0';
    std::wstring value(buffer.data());

    // InstallLocation is commonly stored as REG_EXPAND_SZ. Expand it before
    // asking std::filesystem to inspect the path.
    if (type == REG_EXPAND_SZ) {
        const DWORD expanded_size =
            ExpandEnvironmentStringsW(value.c_str(), nullptr, 0);
        if (expanded_size == 0 || expanded_size > 32768) {
            return {};
        }

        std::vector<wchar_t> expanded(expanded_size, L'\0');
        const DWORD expanded_written = ExpandEnvironmentStringsW(
            value.c_str(),
            expanded.data(),
            expanded_size
        );
        if (expanded_written == 0 || expanded_written > expanded_size) {
            return {};
        }
        return std::wstring(expanded.data());
    }

    return value;
}

std::string registry_root_name(HKEY root)
{
    if (root == HKEY_LOCAL_MACHINE) {
        return "HKEY_LOCAL_MACHINE";
    }

    if (root == HKEY_CURRENT_USER) {
        return "HKEY_CURRENT_USER";
    }

    return "Unknown Registry Root";
}

void scan_registry(
    HKEY root,
    REGSAM view,
    const char* view_name,
    AuditFindingList& findings,
    std::vector<CleanupCandidate>& candidates
)
{
    HKEY uninstall_key = nullptr;

    const LONG open_result = RegOpenKeyExW(
        root,
        kUninstallPath,
        0,
        KEY_READ | view,
        &uninstall_key
    );

    if (open_result != ERROR_SUCCESS) {
        return;
    }

    DWORD index = 0;

    while (true) {
        wchar_t subkey_name[512]{};
        DWORD name_length =
            static_cast<DWORD>(std::size(subkey_name));

        const LONG enum_result = RegEnumKeyExW(
            uninstall_key,
            index,
            subkey_name,
            &name_length,
            nullptr,
            nullptr,
            nullptr,
            nullptr
        );

        if (enum_result == ERROR_NO_MORE_ITEMS) {
            break;
        }

        ++index;

        if (enum_result != ERROR_SUCCESS) {
            continue;
        }

        HKEY app_key = nullptr;

        const LONG app_open = RegOpenKeyExW(
            uninstall_key,
            subkey_name,
            0,
            KEY_READ | view,
            &app_key
        );

        if (app_open != ERROR_SUCCESS) {
            continue;
        }

        const std::wstring display_name =
            read_registry_string(app_key, L"DisplayName");

        const std::wstring display_version =
            read_registry_string(app_key, L"DisplayVersion");

        const std::wstring publisher =
            read_registry_string(app_key, L"Publisher");

        const std::wstring install_location =
            read_registry_string(app_key, L"InstallLocation");

        const std::wstring uninstall_string =
            read_registry_string(app_key, L"UninstallString");

        const bool matched =
            contains_ultraviewer(display_name) ||
            contains_ultraviewer(subkey_name);

        if (matched) {
            std::ostringstream entry;

            entry << "[REGISTRY]\n";
            entry << "Root: "
                  << registry_root_name(root) << "\n";
            entry << "View: " << view_name << "\n";
            entry << "Key: "
                  << to_utf8(subkey_name) << "\n";

            entry << "Display name: "
                  << to_utf8(display_name) << "\n";

            entry << "Version: "
                  << (display_version.empty()
                      ? "Unknown"
                      : to_utf8(display_version))
                  << "\n";

            entry << "Publisher: "
                  << (publisher.empty()
                      ? "Unknown"
                      : to_utf8(publisher))
                  << "\n";

            entry << "Install location: "
                  << (install_location.empty()
                      ? "Not provided"
                      : to_utf8(install_location))
                  << "\n";

            entry << "Uninstall command: "
                  << (uninstall_string.empty()
                      ? "Not provided"
                      : to_utf8(uninstall_string))
                  << "\n";

            append_finding(findings, entry.str());

            CleanupCandidate candidate;
            candidate.kind = CleanupTargetKind::RegistryKey;
            candidate.risk = CleanupRisk::Protected;
            candidate.display_name = to_utf8(display_name);
            candidate.exact_target =
                registry_root_name(root) + "\\" +
                to_utf8(kUninstallPath) + "\\" +
                to_utf8(subkey_name) + " (" + view_name + ")";
            candidate.evidence =
                std::string("Uninstall entry matched product name or subkey text; view: ") +
                view_name +
                ". Ownership has not yet been independently verified.";
            candidate.identity_verified = false;
            candidates.push_back(std::move(candidate));
        }

        // Only a matching UltraViewer uninstall entry may contribute a
        // filesystem candidate. Other installed applications are ignored.
        if (matched && !install_location.empty()) {
            std::error_code file_error;
            const std::filesystem::path install_path(install_location);
            const bool exists = std::filesystem::exists(install_path, file_error);

            if (!file_error && exists) {
                std::ostringstream file_entry;
                file_entry << "[FILESYSTEM]\n";
                file_entry << "Install location exists: "
                           << to_utf8(install_location) << "\n";
                append_finding(findings, file_entry.str());

                CleanupCandidate file_candidate;
                file_candidate.kind = CleanupTargetKind::File;
                file_candidate.risk = CleanupRisk::Protected;
                file_candidate.display_name = to_utf8(display_name);
                file_candidate.exact_target = to_utf8(install_location);
                file_candidate.evidence =
                    "Path came from a matching uninstall entry; "
                    "file ownership and contents are not yet verified.";
                file_candidate.identity_verified = false;
                candidates.push_back(std::move(file_candidate));
            } else if (file_error) {
                append_finding(findings,
                    "[FILESYSTEM]\n"
                    "Could not inspect the matching install location: " +
                    to_utf8(install_location) + "\n");
            }
        }

        RegCloseKey(app_key);
    }

    RegCloseKey(uninstall_key);
}

std::wstring service_state_name(DWORD state)
{
    switch (state) {
    case SERVICE_STOPPED:
        return L"Stopped";

    case SERVICE_START_PENDING:
        return L"Start pending";

    case SERVICE_STOP_PENDING:
        return L"Stop pending";

    case SERVICE_RUNNING:
        return L"Running";

    case SERVICE_CONTINUE_PENDING:
        return L"Continue pending";

    case SERVICE_PAUSE_PENDING:
        return L"Pause pending";

    case SERVICE_PAUSED:
        return L"Paused";

    default:
        return L"Unknown";
    }
}

std::wstring query_service_binary_path(
    SC_HANDLE service
)
{
    DWORD required_size = 0;

    QueryServiceConfigW(
        service,
        nullptr,
        0,
        &required_size
    );

    if (required_size == 0) {
        return {};
    }

    std::vector<BYTE> buffer(required_size);

    auto* config =
        reinterpret_cast<QUERY_SERVICE_CONFIGW*>(
            buffer.data()
        );

    if (!QueryServiceConfigW(
        service,
        config,
        required_size,
        &required_size
    )) {
        return {};
    }

    return config->lpBinaryPathName
        ? config->lpBinaryPathName
        : L"";
}

void scan_services(
    AuditFindingList& findings,
    std::vector<CleanupCandidate>& candidates
)
{
    SC_HANDLE manager = OpenSCManagerW(
        nullptr,
        nullptr,
        SC_MANAGER_ENUMERATE_SERVICE
    );

    if (!manager) {
        append_finding(findings,
            "[SERVICE]\n"
            "Could not access Service Control Manager."
        );
        return;
    }

    // Page through the service list. A single EnumServicesStatusExW call
    // can return ERROR_MORE_DATA on machines with many installed services.
    std::vector<BYTE> buffer(64 * 1024);
    DWORD resume_handle = 0;
    bool scan_complete = false;

    while (!scan_complete) {
        DWORD bytes_needed = 0;
        DWORD services_returned = 0;
        const DWORD previous_resume = resume_handle;

        const BOOL enumerated = EnumServicesStatusExW(
            manager,
            SC_ENUM_PROCESS_INFO,
            SERVICE_WIN32,
            SERVICE_STATE_ALL,
            buffer.data(),
            static_cast<DWORD>(buffer.size()),
            &bytes_needed,
            &services_returned,
            &resume_handle,
            nullptr
        );
        // Capture immediately: OpenServiceW and QueryServiceConfigW below
        // may overwrite the thread's last-error value.
        const DWORD enumeration_error =
            enumerated ? ERROR_SUCCESS : GetLastError();

        if (services_returned > 0) {
            auto* services =
                reinterpret_cast<ENUM_SERVICE_STATUS_PROCESSW*>(
                    buffer.data()
                );

            for (DWORD i = 0; i < services_returned; ++i) {
                const auto& item = services[i];
                SC_HANDLE service = OpenServiceW(
                    manager,
                    item.lpServiceName,
                    SERVICE_QUERY_CONFIG | SERVICE_QUERY_STATUS
                );

                std::wstring binary_path;
                if (service) {
                    binary_path = query_service_binary_path(service);
                }

                const bool exact_known_service =
                    equals_case_insensitive(item.lpServiceName, L"UltraViewService");
                const bool matched =
                    exact_known_service ||
                    contains_ultraviewer(item.lpDisplayName) ||
                    contains_ultraviewer(binary_path);

                if (matched) {
                    std::ostringstream entry;
                    entry << "[WINDOWS SERVICE]\n";
                    entry << "Service name: "
                          << to_utf8(item.lpServiceName) << "\n";
                    entry << "Display name: "
                          << to_utf8(item.lpDisplayName) << "\n";
                    entry << "Status: "
                          << to_utf8(service_state_name(
                              item.ServiceStatusProcess.dwCurrentState
                          )) << "\n";
                    entry << "Process ID: "
                          << item.ServiceStatusProcess.dwProcessId
                          << "\n";
                    entry << "Binary path: "
                          << (binary_path.empty()
                              ? "Unavailable"
                              : to_utf8(binary_path))
                          << "\n";
                    append_finding(findings, entry.str());

                    CleanupCandidate candidate;
                    candidate.kind = CleanupTargetKind::WindowsService;
                    candidate.risk = CleanupRisk::Protected;
                    candidate.display_name = to_utf8(item.lpDisplayName);
                    candidate.exact_target = to_utf8(item.lpServiceName);
                    candidate.evidence =
                        std::string(exact_known_service
                            ? "Exact service name observed in multiple UltraViewer uninstall inventories; "
                            : "Service display name or binary path contains UltraViewer; ") +
                        "live ImagePath containment, binary signature and product metadata "
                        "must be verified before this candidate can ever be deleted. "
                        "See docs/ULTRAVIEWER-IDENTIFIERS.md.";
                    candidate.identity_verified = false;
                    candidates.push_back(std::move(candidate));
                }

                if (service) {
                    CloseServiceHandle(service);
                }
            }
        }

        if (enumerated) {
            scan_complete = true;
            continue;
        }

        if (enumeration_error != ERROR_MORE_DATA) {
            append_finding(findings,
                "[SERVICE]\n"
                "Service enumeration stopped because Windows returned an error."
            );
            break;
        }

        if (services_returned == 0) {
            if (bytes_needed <= buffer.size() ||
                bytes_needed > 16u * 1024u * 1024u) {
                append_finding(findings,
                    "[SERVICE]\n"
                    "Service enumeration could not make forward progress."
                );
                break;
            }
            buffer.resize(bytes_needed);
        } else if (resume_handle == previous_resume) {
            append_finding(findings,
                "[SERVICE]\n"
                "Service enumeration returned more data without advancing."
            );
            break;
        }
    }

    CloseServiceHandle(manager);
}

void scan_processes(AuditFindingList& findings)
{
    HANDLE snapshot = CreateToolhelp32Snapshot(
        TH32CS_SNAPPROCESS,
        0
    );

    if (snapshot == INVALID_HANDLE_VALUE) {
        return;
    }

    PROCESSENTRY32W process{};
    process.dwSize = sizeof(process);

    if (Process32FirstW(snapshot, &process)) {
        do {
            if (contains_ultraviewer(process.szExeFile)) {
                std::ostringstream entry;

                entry << "[PROCESS]\n";
                entry << "Name: "
                      << to_utf8(process.szExeFile) << "\n";
                entry << "PID: "
                      << process.th32ProcessID << "\n";

                append_finding(findings, entry.str());
            }

        } while (Process32NextW(snapshot, &process));
    }

    CloseHandle(snapshot);
}

} // namespace

AuditReport SystemAudit::run()
{
    AuditReport report;
    AuditFindingList findings;
    std::vector<CleanupCandidate> cleanup_candidates;

    // Registry detection
    scan_registry(
        HKEY_LOCAL_MACHINE,
        KEY_WOW64_64KEY,
        "64-bit",
        findings,
        cleanup_candidates
    );

    scan_registry(
        HKEY_LOCAL_MACHINE,
        KEY_WOW64_32KEY,
        "32-bit",
        findings,
        cleanup_candidates
    );

    scan_registry(
        HKEY_CURRENT_USER,
        KEY_WOW64_64KEY,
        "64-bit",
        findings,
        cleanup_candidates
    );

    scan_registry(
        HKEY_CURRENT_USER,
        KEY_WOW64_32KEY,
        "32-bit",
        findings,
        cleanup_candidates
    );

    // Windows service detection
    scan_services(findings, cleanup_candidates);

    // Running process detection
    scan_processes(findings);

    report.found = !findings.empty();
    report.cleanup_candidates = std::move(cleanup_candidates);
    const auto preview = CleanupPreviewBuilder::build(
        report.cleanup_candidates
    );

    std::ostringstream details;

    details << "ULTRAVIEWER SYSTEM AUDIT\n";
    details << "========================\n\n";

    details << "Total matching entries: "
            << findings.size() << "\n";
    details << "Cleanup preview candidates: "
            << report.cleanup_candidates.size() << "\n";
    details << "Protected candidates: "
            << preview.protected_count() << "\n";
    details << "Executable cleanup actions: 0 (backup/restore not enabled)\n\n";

    if (findings.empty()) {
        report.summary = "No matching components detected";

        details << "No matching entries were detected in "
                << "the scanned Registry locations, Windows "
                << "services or running processes.\n\n";

        details << "Note: This audit does not inspect every "
                << "file or every possible Registry location.";
    } else {
        report.summary =
            "Potential UltraViewer components detected";

        for (const auto& finding : findings) {
            details << finding << "\n";
            details << "------------------------\n";
        }

        details << "\nNo system changes were made.";
    }

    report.details = details.str();

    return report;
}

} // namespace uvr::core
