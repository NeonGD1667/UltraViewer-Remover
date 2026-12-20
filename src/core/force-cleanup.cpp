#include "core/force-cleanup.hpp"

#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <array>
#include <cwchar>
#include <exception>
#include <utility>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace uvr::core {
namespace {

std::wstring environment_path(const wchar_t* name)
{
    const DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
    if (needed == 0 || needed > 32768) return {};
    std::wstring value(needed, L'\0');
    const DWORD written = GetEnvironmentVariableW(name, value.data(), needed);
    if (written == 0 || written >= needed) return {};
    value.resize(written);
    return value;
}

bool has_running_ultraviewer_process()
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return true;

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (_wcsicmp(entry.szExeFile, L"UltraViewer.exe") == 0 ||
                _wcsicmp(entry.szExeFile, L"unins000.exe") == 0) {
                found = true;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    } else {
        found = true;
    }
    CloseHandle(snapshot);
    return found;
}

bool has_remaining_vendor_uninstaller()
{
    const wchar_t* roots[] = {L"ProgramW6432", L"ProgramFiles", L"ProgramFiles(x86)"};
    for (const auto* variable : roots) {
        const DWORD needed = GetEnvironmentVariableW(variable, nullptr, 0);
        if (needed == 0 || needed > 32768) continue;
        std::wstring root(needed, L'\\0');
        const DWORD written = GetEnvironmentVariableW(variable, root.data(), needed);
        if (written == 0 || written >= needed) continue;
        root.resize(written);
        const auto install = std::filesystem::path(root) / L"UltraViewer";
        if (GetFileAttributesW((install / L"unins000.exe").c_str()) != INVALID_FILE_ATTRIBUTES ||
            GetFileAttributesW((install / L"UltraViewer.exe").c_str()) != INVALID_FILE_ATTRIBUTES) {
            return true;
        }
    }
    return false;
}

bool has_reparse_attribute(const std::filesystem::path& path)
{
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes == INVALID_FILE_ATTRIBUTES ||
           (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

bool remove_tree_without_following_reparse_points(
    const std::filesystem::path& root,
    std::error_code& error)
{
    std::vector<std::filesystem::path> entries;
    std::filesystem::recursive_directory_iterator it(
        root, std::filesystem::directory_options::none, error), end;
    if (error) return false;

    for (; it != end; it.increment(error)) {
        if (error) return false;
        const auto current = it->path();
        const DWORD attributes = GetFileAttributesW(current.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            error = std::error_code(static_cast<int>(GetLastError()),
                                    std::system_category());
            return false;
        }
        if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
            it.disable_recursion_pending();
        }
        entries.push_back(current);
    }
    if (error) return false;

    std::sort(entries.begin(), entries.end(),
        [](const auto& left, const auto& right) {
            return left.native().size() > right.native().size();
        });
    for (const auto& entry : entries) {
        std::filesystem::remove(entry, error);
        if (error) return false;
    }
    std::filesystem::remove(root, error);
    return !error;
}

bool remove_exact_product_directory(const std::wstring& base,
                                    const wchar_t* label,
                                    std::string& details,
                                    std::string& error)
{
    if (base.empty()) return true;
    std::error_code ec;
    const auto base_path = std::filesystem::canonical(base, ec);
    if (ec || !std::filesystem::is_directory(base_path, ec) || ec) return true;

    const auto target = base_path / L"UltraViewer";
    const auto status = std::filesystem::symlink_status(target, ec);
    if (ec == std::errc::no_such_file_or_directory ||
        status.type() == std::filesystem::file_type::not_found) return true;
    if (ec) {
        error = "Could not inspect an exact UltraViewer data directory.";
        return false;
    }
    if (status.type() != std::filesystem::file_type::directory ||
        has_reparse_attribute(target)) {
        details += "RETAINED: ";
        details += label;
        details += " (not a normal directory or is a reparse point).\n";
        return true;
    }

    const auto canonical_target = std::filesystem::canonical(target, ec);
    if (ec || canonical_target.parent_path() != base_path ||
        canonical_target.filename() != L"UltraViewer") {
        details += "RETAINED: ";
        details += label;
        details += " (path boundary validation failed).\n";
        return true;
    }

    if (!remove_tree_without_following_reparse_points(canonical_target, ec)) {
        details += "PARTIALLY REMOVED / RETAINED: ";
        details += label;
        details += " (";
        details += ec.message();
        details += ").\\n";
        ec.clear();
        return true;
    }
    details += "REMOVED: ";
    details += label;
    details += "\\UltraViewer\n";
    return true;
}

bool delete_exact_registry_key(HKEY root, const wchar_t* path, REGSAM view,
                               const char* label, std::string& details)
{
    HKEY key = nullptr;
    const LONG opened = RegOpenKeyExW(root, path, 0, KEY_WRITE | view, &key);
    if (opened == ERROR_FILE_NOT_FOUND) return true;
    if (opened != ERROR_SUCCESS) {
        details += "RETAINED: ";
        details += label;
        details += " (Registry access denied or unavailable).\n";
        return true;
    }

    const LONG tree_result = RegDeleteTreeW(key, nullptr);
    RegCloseKey(key);
    if (tree_result != ERROR_SUCCESS && tree_result != ERROR_FILE_NOT_FOUND) {
        details += "RETAINED: ";
        details += label;
        details += " (could not remove key contents).\n";
        return true;
    }

    const LONG key_result = RegDeleteKeyExW(root, path, view, 0);
    if (key_result != ERROR_SUCCESS && key_result != ERROR_FILE_NOT_FOUND) {
        details += "RETAINED: ";
        details += label;
        details += " (could not remove key).\n";
        return true;
    }
    details += "REMOVED: ";
    details += label;
    details += "\n";
    return true;
}

} // namespace

bool force_cleanup_verified_traces(std::string& details, std::string& error)
{
    try {
        details.clear();
        error.clear();
        if (has_running_ultraviewer_process()) {
            error = "UltraViewer or its uninstaller is still running, or the process list could not be read. Close the vendor wizard and retry.";
            return false;
        }
        if (has_remaining_vendor_uninstaller()) {
            error = "UltraViewer installation files are still present in a standard install folder. Finish the vendor uninstall successfully before force cleanup.";
            return false;
        }

        const std::array<std::pair<const wchar_t*, const wchar_t*>, 3> data_roots{{
            {L"APPDATA", L"Current-user Roaming AppData"},
            {L"LOCALAPPDATA", L"Current-user Local AppData"},
            {L"PROGRAMDATA", L"Machine-wide ProgramData"}
        }};
        for (const auto& [variable, label] : data_roots) {
            if (!remove_exact_product_directory(environment_path(variable),
                                                 label, details, error)) {
                return false;
            }
        }

        const std::array<std::pair<const wchar_t*, const wchar_t*>, 3> install_roots{{
            {L"ProgramW6432", L"64-bit Program Files"},
            {L"ProgramFiles", L"Program Files"},
            {L"ProgramFiles(x86)", L"Program Files (x86)"}
        }};
        for (const auto& [variable, label] : install_roots) {
            if (!remove_exact_product_directory(environment_path(variable),
                                                 label, details, error)) {
                return false;
            }
        }

        delete_exact_registry_key(HKEY_LOCAL_MACHINE, L"SOFTWARE\\UltraViewer",
                                  KEY_WOW64_64KEY, "HKLM 64-bit UltraViewer key", details);
        delete_exact_registry_key(HKEY_LOCAL_MACHINE, L"SOFTWARE\\UltraViewer",
                                  KEY_WOW64_32KEY, "HKLM 32-bit UltraViewer key", details);
        delete_exact_registry_key(HKEY_CURRENT_USER,
            L"Software\\VB and VBA Program Settings\\UltraViewer_Desktop",
            KEY_WOW64_64KEY, "HKCU 64-bit UltraViewer_Desktop key", details);
        delete_exact_registry_key(HKEY_CURRENT_USER,
            L"Software\\VB and VBA Program Settings\\UltraViewer_Desktop",
            KEY_WOW64_32KEY, "HKCU 32-bit UltraViewer_Desktop key", details);

        details += "\nRETAINED FOR SAFETY: Windows services, startup commands, ";
        details += "Windows Error Reporting, unknown paths and other user profiles. ";
        details += "These require independent live ownership verification.\n";
        return true;
    }
    catch (const std::exception&) {
        error = "An unexpected error occurred during force cleanup.";
        return false;
    }
}

} // namespace uvr::core
