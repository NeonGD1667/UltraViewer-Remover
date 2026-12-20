#include "core/audit-history.hpp"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace uvr::core {

namespace {

std::wstring history_directory()
{
    const DWORD required = GetEnvironmentVariableW(
        L"LOCALAPPDATA", nullptr, 0
    );

    if (required == 0) {
        return {};
    }

    std::wstring base(static_cast<std::size_t>(required), L'\\0');
    const DWORD written = GetEnvironmentVariableW(
        L"LOCALAPPDATA", base.data(), required
    );

    if (written == 0 || written >= required) {
        return {};
    }

    base.resize(written);
    return base + L"\\UltraViewerRemover";
}

std::string path_to_utf8(const std::wstring& value)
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

    std::string result(static_cast<std::size_t>(required), '\\0');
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

} // namespace

std::string AuditHistory::file_path()
{
    const auto directory = history_directory();

    if (directory.empty()) {
        return {};
    }

    return path_to_utf8(directory + L"\\activity.log");
}

bool AuditHistory::append(
    const AuditReport& report,
    std::string& error
)
{
    const auto directory = history_directory();

    if (directory.empty()) {
        error = "LOCALAPPDATA environment variable is unavailable.";
        return false;
    }

    if (!CreateDirectoryW(directory.c_str(), nullptr) &&
        GetLastError() != ERROR_ALREADY_EXISTS) {
        error = "Could not create the activity log directory.";
        return false;
    }

    const std::filesystem::path path =
        std::filesystem::path(directory) / L"activity.log";

    std::ofstream output(path, std::ios::binary | std::ios::app);

    if (!output) {
        error = "Could not open the activity log file for writing.";
        return false;
    }

    SYSTEMTIME now{};
    GetLocalTime(&now);

    output << "==================================================\n";
    output << "Audit time: "
           << now.wYear << '-'
           << (now.wMonth < 10 ? "0" : "") << now.wMonth << '-'
           << (now.wDay < 10 ? "0" : "") << now.wDay << ' '
           << (now.wHour < 10 ? "0" : "") << now.wHour << ':'
           << (now.wMinute < 10 ? "0" : "") << now.wMinute << ':'
           << (now.wSecond < 10 ? "0" : "") << now.wSecond << "\n";
    output << "Result: " << report.summary << "\n\n";
    output << report.details << "\n\n";

    output.flush();

    if (!output) {
        error = "An error occurred while writing the activity log.";
        return false;
    }

    return true;
}

} // namespace uvr::core
