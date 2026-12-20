#include "core/system-diagnostics.hpp"
#include "core/audit-collection.hpp"

#include <windows.h>
#include <winsvc.h>

#include <cstddef>
#include <string>
#include <vector>

namespace uvr::core {

namespace {

std::string to_utf8(const std::wstring& value)
{
    if (value.empty()) {
        return {};
    }

    const int required = WideCharToMultiByte(
        CP_UTF8, 0, value.c_str(), -1, nullptr, 0, nullptr, nullptr
    );

    if (required <= 1) {
        return {};
    }

    std::string result(static_cast<std::size_t>(required), '\0');
    const int written = WideCharToMultiByte(
        CP_UTF8, 0, value.c_str(), -1, result.data(), required,
        nullptr, nullptr
    );

    if (written <= 1) {
        return {};
    }

    result.resize(static_cast<std::size_t>(written - 1));
    return result;
}

std::wstring read_registry_value(const wchar_t* name)
{
    constexpr wchar_t key_path[] =
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";

    DWORD type = 0;
    DWORD bytes = 0;

    const LSTATUS size_status = RegGetValueW(
        HKEY_LOCAL_MACHINE,
        key_path,
        name,
        RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_SUBKEY_WOW6464KEY,
        &type,
        nullptr,
        &bytes
    );

    if (size_status != ERROR_SUCCESS || bytes < sizeof(wchar_t)) {
        return {};
    }

    std::vector<wchar_t> buffer(
        static_cast<std::size_t>(bytes / sizeof(wchar_t)) + 1,
        L'\0'
    );

    const LSTATUS read_status = RegGetValueW(
        HKEY_LOCAL_MACHINE,
        key_path,
        name,
        RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_SUBKEY_WOW6464KEY,
        &type,
        buffer.data(),
        &bytes
    );

    if (read_status != ERROR_SUCCESS) {
        return {};
    }

    buffer.back() = L'\0';
    return std::wstring(buffer.data());
}

bool is_administrator()
{
    HANDLE token = nullptr;

    if (!OpenProcessToken(
        GetCurrentProcess(),
        TOKEN_QUERY,
        &token
    )) {
        return false;
    }

    TOKEN_ELEVATION elevation{};
    DWORD returned = 0;

    const BOOL queried = GetTokenInformation(
        token,
        TokenElevation,
        &elevation,
        sizeof(elevation),
        &returned
    );

    CloseHandle(token);
    return queried && elevation.TokenIsElevated != 0;
}

std::string architecture_name(WORD architecture)
{
    switch (architecture) {
    case PROCESSOR_ARCHITECTURE_AMD64:
        return "x64";
    case PROCESSOR_ARCHITECTURE_ARM64:
        return "ARM64";
    case PROCESSOR_ARCHITECTURE_INTEL:
        return "x86";
    default:
        return "Unknown";
    }
}

} // namespace

DiagnosticsReport SystemDiagnostics::run()
{
    DiagnosticsReport report;
    report.administrator = is_administrator();

    SYSTEM_INFO system_info{};
    GetNativeSystemInfo(&system_info);

    SC_HANDLE manager = OpenSCManagerW(
        nullptr,
        nullptr,
        SC_MANAGER_CONNECT
    );

    report.service_manager_accessible = manager != nullptr;

    if (manager) {
        CloseServiceHandle(manager);
    }

    const auto product_name = read_registry_value(L"ProductName");
    const auto display_version = read_registry_value(L"DisplayVersion");
    const auto build_number = read_registry_value(L"CurrentBuildNumber");

    report.details =
        "SYSTEM DIAGNOSTICS\n"
        "==================\n";

    report.details += "C++26 std::inplace_vector: ";
    report.details += kUsesStdInplaceVector ? "Available" : "Fallback active";
    report.details += "\n";

    report.details += "Windows: ";
    report.details += product_name.empty()
        ? "Unknown"
        : to_utf8(product_name);
    report.details += "\n";

    report.details += "Display version: ";
    report.details += display_version.empty()
        ? "Unknown"
        : to_utf8(display_version);
    report.details += "\n";

    report.details += "Build: ";
    report.details += build_number.empty()
        ? "Unknown"
        : to_utf8(build_number);
    report.details += "\n";

    report.details += "Native architecture: ";
    report.details += architecture_name(
        system_info.wProcessorArchitecture
    );
    report.details += "\n";

    report.details += "Administrator: ";
    report.details += report.administrator ? "Yes" : "No";
    report.details += "\n";

    report.details += "Service Control Manager access: ";
    report.details += report.service_manager_accessible
        ? "Available"
        : "Unavailable";
    report.details += "\n";

    report.details +=
        "\nDiagnostics are informational; no system changes were made.";

    return report;
}

} // namespace uvr::core
