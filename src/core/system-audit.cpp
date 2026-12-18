
#include "core/system-audit.hpp"

#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cwctype>
#include <sstream>
#include <string>
#include <vector>

namespace uvr::core {

namespace {

constexpr wchar_t kUninstallPath[] =
    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall";

bool contains_ultraviewer(const std::wstring& value)
{
    constexpr wchar_t target[] = L"ultraviewer";

    std::wstring normalized = value;

    std::transform(
        normalized.begin(),
        normalized.end(),
        normalized.begin(),
        [](wchar_t ch) {
            return static_cast<wchar_t>(std::towlower(ch));
        }
    );

    return normalized.find(target) != std::wstring::npos;
}

std::wstring read_registry_string(
    HKEY key,
    const wchar_t* value_name
)
{
    DWORD type = 0;
    DWORD size = 0;

    const LONG query_result = RegQueryValueExW(
        key,
        value_name,
        nullptr,
        &type,
        nullptr,
        &size
    );

    if (query_result != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ) ||
        size < sizeof(wchar_t)) {
        return {};
    }

    std::vector<wchar_t> buffer(
        size / sizeof(wchar_t) + 1,
        L'\0'
    );

    const LONG read_result = RegQueryValueExW(
        key,
        value_name,
        nullptr,
        &type,
        reinterpret_cast<BYTE*>(buffer.data()),
        &size
    );

    if (read_result != ERROR_SUCCESS) {
        return {};
    }

    buffer.back() = L'\0';

    return std::wstring(buffer.data());
}

std::string to_utf8(const std::wstring& value)
{
    if (value.empty()) {
        return {};
    }

    const int required_size = WideCharToMultiByte(
        CP_UTF8,
        0,
        value.c_str(),
        -1,
        nullptr,
        0,
        nullptr,
        nullptr
    );

    if (required_size <= 0) {
        return {};
    }

    std::string result(
        static_cast<std::size_t>(required_size),
        '\0'
    );

    const int converted = WideCharToMultiByte(
        CP_UTF8,
        0,
        value.c_str(),
        -1,
        result.data(),
        required_size,
        nullptr,
        nullptr
    );

    if (converted <= 0) {
        return {};
    }

    result.resize(static_cast<std::size_t>(converted - 1));

    return result;
}

void scan_registry_root(
    HKEY root,
    REGSAM registry_view,
    const wchar_t* root_name,
    std::vector<std::string>& findings
)
{
    HKEY uninstall_key = nullptr;

    const LONG open_result = RegOpenKeyExW(
        root,
        kUninstallPath,
        0,
        KEY_READ | registry_view,
        &uninstall_key
    );

    if (open_result != ERROR_SUCCESS) {
        return;
    }

    DWORD index = 0;
    wchar_t subkey_name[512];

    while (true) {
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

        if (enum_result != ERROR_SUCCESS) {
            ++index;
            continue;
        }

        ++index;

        HKEY app_key = nullptr;

        const LONG app_result = RegOpenKeyExW(
            uninstall_key,
            subkey_name,
            0,
            KEY_READ | registry_view,
            &app_key
        );

        if (app_result != ERROR_SUCCESS) {
            continue;
        }

        const std::wstring display_name =
            read_registry_string(app_key, L"DisplayName");

        const std::wstring display_version =
            read_registry_string(app_key, L"DisplayVersion");

        if (contains_ultraviewer(display_name) ||
            contains_ultraviewer(subkey_name)) {

            std::ostringstream entry;

            entry << "[Registry] "
                  << root_name
                  << "\n  Name: "
                  << to_utf8(display_name.empty()
                      ? subkey_name
                      : display_name);

            if (!display_version.empty()) {
                entry << "\n  Version: "
                      << to_utf8(display_version);
            }

            findings.push_back(entry.str());
        }

        RegCloseKey(app_key);
    }

    RegCloseKey(uninstall_key);
}

void scan_processes(std::vector<std::string>& findings)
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
            const std::wstring process_name =
                process.szExeFile;

            if (contains_ultraviewer(process_name)) {
                std::ostringstream entry;

                entry << "[Process] "
                      << to_utf8(process_name)
                      << "\n  PID: "
                      << process.th32ProcessID;

                findings.push_back(entry.str());
            }

        } while (Process32NextW(snapshot, &process));
    }

    CloseHandle(snapshot);
}

} // namespace

AuditReport SystemAudit::run()
{
    AuditReport report;
    std::vector<std::string> findings;

    scan_registry_root(
        HKEY_LOCAL_MACHINE,
        KEY_WOW64_64KEY,
        "HKEY_LOCAL_MACHINE (64-bit)",
        findings
    );

    scan_registry_root(
        HKEY_LOCAL_MACHINE,
        KEY_WOW64_32KEY,
        "HKEY_LOCAL_MACHINE (32-bit)",
        findings
    );

    scan_registry_root(
        HKEY_CURRENT_USER,
        KEY_WOW64_64KEY,
        "HKEY_CURRENT_USER (64-bit)",
        findings
    );

    scan_registry_root(
        HKEY_CURRENT_USER,
        KEY_WOW64_32KEY,
        "HKEY_CURRENT_USER (32-bit)",
        findings
    );

    scan_processes(findings);

    report.found = !findings.empty();

    if (report.found) {
        report.summary =
            "Potential UltraViewer components found";

        std::ostringstream details;

        details << "Audit completed.\n\n";

        for (const auto& finding : findings) {
            details << finding << "\n\n";
        }

        report.details = details.str();
    } else {
        report.summary =
            "No UltraViewer entries detected";

        report.details =
            "The audit did not find matching entries "
            "in the checked Registry locations or "
            "running process list.\n\n"
            "This does not guarantee that every "
            "UltraViewer-related file or service "
            "has been removed.";
    }

    return report;
}

} // namespace uvr::core
