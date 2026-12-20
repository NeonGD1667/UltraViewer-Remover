#include "core/audit-history.hpp"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <system_error>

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

    std::wstring base(static_cast<std::size_t>(required), L'\0');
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


std::string json_escape(const std::string& value)
{
    std::ostringstream escaped;
    for (const unsigned char ch : value) {
        switch (ch) {
        case '"': escaped << "\\\""; break;
        case '\\': escaped << "\\\\"; break;
        case '\b': escaped << "\\b"; break;
        case '\f': escaped << "\\f"; break;
        case '\n': escaped << "\\n"; break;
        case '\r': escaped << "\\r"; break;
        case '\t': escaped << "\\t"; break;
        default:
            if (ch < 0x20) {
                escaped << "\\u"
                        << std::hex << std::setw(4)
                        << std::setfill('0')
                        << static_cast<unsigned int>(ch)
                        << std::dec;
            } else {
                escaped << static_cast<char>(ch);
            }
        }
    }
    return escaped.str();
}

std::string csv_escape(const std::string& value)
{
    std::string escaped = "\"";
    for (const char ch : value) {
        if (ch == '"') {
            escaped += "\"\"";
        } else {
            escaped += ch;
        }
    }
    escaped += '"';
    return escaped;
}

std::string current_timestamp()
{
    SYSTEMTIME now{};
    GetLocalTime(&now);

    std::ostringstream timestamp;
    timestamp << now.wYear << '-'
              << std::setw(2) << std::setfill('0') << now.wMonth << '-'
              << std::setw(2) << std::setfill('0') << now.wDay << 'T'
              << std::setw(2) << std::setfill('0') << now.wHour << ':'
              << std::setw(2) << std::setfill('0') << now.wMinute << ':'
              << std::setw(2) << std::setfill('0') << now.wSecond;
    return timestamp.str();
}

} // namespace

std::string AuditHistory::file_path()
{
    const auto directory = history_directory();
    return directory.empty() ? std::string{} :
        path_to_utf8(directory + L"\\activity.log");
}

std::string AuditHistory::json_file_path()
{
    const auto directory = history_directory();
    return directory.empty() ? std::string{} :
        path_to_utf8(directory + L"\\activity.jsonl");
}

std::string AuditHistory::csv_file_path()
{
    const auto directory = history_directory();
    return directory.empty() ? std::string{} :
        path_to_utf8(directory + L"\\activity.csv");
}

bool AuditHistory::append_action(
    const std::string& action,
    const std::string& result,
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

    const auto path = std::filesystem::path(directory) / L"activity.log";
    std::ofstream output(path, std::ios::binary | std::ios::app);
    if (!output) {
        error = "Could not open the activity log file for writing.";
        return false;
    }
    output << "==================================================\n";
    output << "Action time: " << current_timestamp() << "\n";
    output << "Action: " << action << "\n";
    output << "Result: " << result << "\n\n";
    output.flush();
    if (!output) {
        error = "Could not append the cleanup action to activity.log.";
        return false;
    }
    return true;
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

    const std::string timestamp = current_timestamp();

    output << "==================================================\n";
    output << "Audit time: " << timestamp << "\n";
    output << "Result: " << report.summary << "\n\n";
    output << report.details << "\n\n";
    output.flush();

    if (!output) {
        error = "An error occurred while writing the activity log.";
        return false;
    }

    const auto json_path =
        std::filesystem::path(directory) / L"activity.jsonl";
    std::ofstream json_output(
        json_path, std::ios::binary | std::ios::app
    );
    if (!json_output) {
        error = "Could not open the JSONL audit history.";
        return false;
    }

    json_output << "{\"timestamp\":\"" << json_escape(timestamp)
                << "\",\"summary\":\"" << json_escape(report.summary)
                << "\",\"details\":\"" << json_escape(report.details)
                << "\"}\n";
    json_output.flush();
    if (!json_output) {
        error = "Could not append to JSONL audit history.";
        return false;
    }

    const auto csv_path =
        std::filesystem::path(directory) / L"activity.csv";
    std::error_code csv_status_error;
    const bool csv_exists = std::filesystem::exists(csv_path, csv_status_error);
    if (csv_status_error) {
        error = "Could not inspect the CSV audit history file.";
        return false;
    }
    std::ofstream csv_output(
        csv_path, std::ios::binary | std::ios::app
    );
    if (!csv_output) {
        error = "Could not open the CSV audit history.";
        return false;
    }

    if (!csv_exists) {
        csv_output << "timestamp,summary,details\n";
    }
    csv_output << csv_escape(timestamp) << ','
               << csv_escape(report.summary) << ','
               << csv_escape(report.details) << "\n";
    csv_output.flush();
    if (!csv_output) {
        error = "Could not append to CSV audit history.";
        return false;
    }

    return true;
}

} // namespace uvr::core
