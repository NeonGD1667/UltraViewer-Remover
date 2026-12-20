#include "core/force-cleanup.hpp"

#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <winsvc.h>
#include <wintrust.h>
#include <softpub.h>
#include <winver.h>

#include <algorithm>
#include <array>
#include <cwchar>
#include <cwctype>
#include <exception>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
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

std::wstring lowercase(std::wstring value)
{
    std::transform(value.begin(), value.end(), value.begin(),
        [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
    return value;
}

bool contains_case_insensitive(const std::wstring& value, const std::wstring& needle)
{
    return lowercase(value).find(lowercase(needle)) != std::wstring::npos;
}

bool is_process_elevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elevation{};
    DWORD returned = 0;
    const BOOL queried = GetTokenInformation(
        token, TokenElevation, &elevation, sizeof(elevation), &returned);
    CloseHandle(token);
    return queried && elevation.TokenIsElevated != 0;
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
                _wcsicmp(entry.szExeFile, L"UltraViewer_Service.exe") == 0 ||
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

bool has_remaining_vendor_uninstaller(const std::wstring& expected_install)
{
    if (!expected_install.empty()) {
        const auto install = std::filesystem::path(expected_install);
        if (GetFileAttributesW((install / L"unins000.exe").c_str()) != INVALID_FILE_ATTRIBUTES ||
            GetFileAttributesW((install / L"UltraViewer.exe").c_str()) != INVALID_FILE_ATTRIBUTES) {
            return true;
        }
    }

    const wchar_t* roots[] = {L"ProgramW6432", L"ProgramFiles", L"ProgramFiles(x86)"};
    for (const auto* variable : roots) {
        const auto root = environment_path(variable);
        if (root.empty()) continue;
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
                                    std::string& details)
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
        details += "RETAINED: ";
        details += label;
        details += " (could not inspect the exact product directory).\n";
        return true;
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
        _wcsicmp(canonical_target.filename().c_str(), L"UltraViewer") != 0) {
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
        details += ").\n";
        return true;
    }
    details += "REMOVED: ";
    details += label;
    details += "\\UltraViewer\n";
    return true;
}

bool has_valid_signature(const std::wstring& path)
{
    WINTRUST_FILE_INFO file{};
    file.cbStruct = sizeof(file);
    file.pcwszFilePath = path.c_str();

    WINTRUST_DATA trust{};
    trust.cbStruct = sizeof(trust);
    trust.dwUIChoice = WTD_UI_NONE;
    trust.fdwRevocationChecks = WTD_REVOKE_NONE;
    trust.dwUnionChoice = WTD_CHOICE_FILE;
    trust.pFile = &file;
    trust.dwStateAction = WTD_STATEACTION_VERIFY;
    trust.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;

    GUID policy = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const LONG status = WinVerifyTrust(nullptr, &policy, &trust);
    trust.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr, &policy, &trust);
    return status == ERROR_SUCCESS;
}

bool has_ultraviewer_product_metadata(const std::wstring& path)
{
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &ignored);
    if (size == 0 || size > 4u * 1024u * 1024u) return false;

    std::vector<BYTE> data(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return false;

    struct Translation { WORD language; WORD code_page; };
    Translation* translations = nullptr;
    UINT translation_bytes = 0;
    if (!VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation",
            reinterpret_cast<void**>(&translations), &translation_bytes) ||
        translations == nullptr || translation_bytes < sizeof(Translation)) return false;

    const UINT count = translation_bytes / sizeof(Translation);
    for (UINT i = 0; i < count; ++i) {
        wchar_t query[96]{};
        swprintf_s(query, 96, L"\\StringFileInfo\\%04x%04x\\ProductName",
                   translations[i].language, translations[i].code_page);
        wchar_t* value = nullptr;
        UINT length = 0;
        if (VerQueryValueW(data.data(), query,
                reinterpret_cast<void**>(&value), &length) &&
            value != nullptr && length > 1 &&
            contains_case_insensitive(value, L"UltraViewer")) return true;
    }
    return false;
}

std::wstring query_service_binary_path(SC_HANDLE service)
{
    DWORD required = 0;
    QueryServiceConfigW(service, nullptr, 0, &required);
    if (required == 0 || required > 1024u * 1024u) return {};

    std::vector<BYTE> buffer(required);
    auto* config = reinterpret_cast<QUERY_SERVICE_CONFIGW*>(buffer.data());
    if (!QueryServiceConfigW(service, config, required, &required) ||
        config->lpBinaryPathName == nullptr) return {};
    return config->lpBinaryPathName;
}

bool remove_verified_ultraviewer_service(
    const std::wstring& expected_install,
    std::string& details)
{
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) {
        details += "RETAINED: UltraViewService (Service Control Manager access unavailable).\n";
        return false;
    }

    SC_HANDLE service = OpenServiceW(manager, L"UltraViewService",
        SERVICE_QUERY_CONFIG | SERVICE_QUERY_STATUS | SERVICE_STOP | DELETE);
    if (!service) {
        const DWORD error = GetLastError();
        CloseServiceHandle(manager);
        if (error != ERROR_SERVICE_DOES_NOT_EXIST) {
            details += "RETAINED: UltraViewService (could not open the exact service).\n";
            return false;
        }
        return true;
    }

    const auto raw_image_path = query_service_binary_path(service);
    if (raw_image_path.empty()) {
        details += "RETAINED: UltraViewService (live ImagePath could not be read).\n";
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }

    DWORD expanded_size = ExpandEnvironmentStringsW(raw_image_path.c_str(), nullptr, 0);
    if (expanded_size == 0 || expanded_size > 32768) {
        details += "RETAINED: UltraViewService (ImagePath could not be expanded).\n";
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }
    std::wstring expanded(expanded_size, L'\0');
    const DWORD expanded_written =
        ExpandEnvironmentStringsW(raw_image_path.c_str(), expanded.data(), expanded_size);
    if (expanded_written == 0 || expanded_written > expanded_size) {
        details += "RETAINED: UltraViewService (ImagePath could not be expanded).\n";
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }
    expanded.resize(expanded_written - 1);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(expanded.c_str(), &argc);
    if (!argv || argc < 1) {
        if (argv) LocalFree(argv);
        details += "RETAINED: UltraViewService (ImagePath could not be parsed safely).\n";
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }
    const std::wstring binary_argument = argv[0];
    LocalFree(argv);

    std::error_code ec;
    const auto expected = std::filesystem::canonical(expected_install, ec);
    if (expected_install.empty() || ec || !std::filesystem::is_directory(expected, ec) || ec) {
        details += "RETAINED: UltraViewService (verified installation directory is unavailable).\n";
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }
    const auto binary = std::filesystem::canonical(binary_argument, ec);
    if (ec || !std::filesystem::is_regular_file(binary, ec) || ec ||
        _wcsicmp(binary.parent_path().c_str(), expected.c_str()) != 0 ||
        _wcsicmp(binary.filename().c_str(), L"UltraViewer_Service.exe") != 0 ||
        !has_valid_signature(binary.wstring()) ||
        !has_ultraviewer_product_metadata(binary.wstring())) {
        details += "RETAINED: UltraViewService (ImagePath is not a signed UltraViewer_Service.exe inside the audited installation directory).\n";
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }

    SERVICE_STATUS_PROCESS status{};
    DWORD bytes_needed = 0;
    if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO,
            reinterpret_cast<BYTE*>(&status), sizeof(status), &bytes_needed)) {
        details += "RETAINED: UltraViewService (service status could not be verified).\n";
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }

    if (status.dwCurrentState != SERVICE_STOPPED) {
        SERVICE_STATUS stop_status{};
        if (!ControlService(service, SERVICE_CONTROL_STOP, &stop_status) &&
            GetLastError() != ERROR_SERVICE_NOT_ACTIVE) {
            details += "RETAINED: UltraViewService (verified service could not be stopped).\n";
            CloseServiceHandle(service);
            CloseServiceHandle(manager);
            return false;
        }

        bool stopped = false;
        for (int attempt = 0; attempt < 40; ++attempt) {
            Sleep(250);
            if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO,
                    reinterpret_cast<BYTE*>(&status), sizeof(status), &bytes_needed)) break;
            if (status.dwCurrentState == SERVICE_STOPPED) {
                stopped = true;
                break;
            }
        }
        if (!stopped) {
            details += "RETAINED: UltraViewService (stop operation did not complete).\n";
            CloseServiceHandle(service);
            CloseServiceHandle(manager);
            return false;
        }
    }

    const bool deleted = DeleteService(service) != FALSE;
    if (!deleted) {
        details += "RETAINED: UltraViewService (Windows refused the verified service deletion).\n";
    } else {
        details += "REMOVED: UltraViewService (exact ImagePath, signature and product metadata verified).\n";
    }
    CloseServiceHandle(service);
    CloseServiceHandle(manager);
    return deleted;
}

bool delete_registry_key_if_path_correlates(
    HKEY root, const wchar_t* path, REGSAM view,
    const std::wstring& expected_install, const char* label,
    std::string& details)
{
    HKEY key = nullptr;
    const LONG opened = RegOpenKeyExW(root, path, 0, KEY_READ | KEY_WRITE | view, &key);
    if (opened == ERROR_FILE_NOT_FOUND) return true;
    if (opened != ERROR_SUCCESS) {
        details += "RETAINED: ";
        details += label;
        details += " (Registry key could not be opened).\n";
        return true;
    }

    const auto expected_text = lowercase(
        std::filesystem::path(expected_install).lexically_normal().wstring());
    bool correlated = false;
    for (DWORD index = 0; index < 512; ++index) {
        wchar_t name[512]{};
        DWORD name_length = static_cast<DWORD>(std::size(name));
        DWORD type = 0;
        BYTE data[16384]{};
        DWORD data_size = sizeof(data);
        const LONG result = RegEnumValueW(key, index, name, &name_length,
            nullptr, &type, data, &data_size);
        if (result == ERROR_NO_MORE_ITEMS) break;
        if (result != ERROR_SUCCESS ||
            (type != REG_SZ && type != REG_EXPAND_SZ) ||
            data_size < sizeof(wchar_t) ||
            data_size % sizeof(wchar_t) != 0) continue;

        const auto* chars = reinterpret_cast<const wchar_t*>(data);
        std::wstring value(chars, data_size / sizeof(wchar_t));
        while (!value.empty() && value.back() == L'\0') value.pop_back();
        if (type == REG_EXPAND_SZ) {
            const DWORD needed = ExpandEnvironmentStringsW(value.c_str(), nullptr, 0);
            if (needed > 0 && needed <= 32768) {
                std::wstring expanded(needed, L'\0');
                const DWORD written = ExpandEnvironmentStringsW(
                    value.c_str(), expanded.data(), needed);
                if (written > 0 && written <= needed) {
                    expanded.resize(written - 1);
                    value = std::move(expanded);
                }
            }
        }
        if (!expected_text.empty() &&
            lowercase(value).find(expected_text) != std::wstring::npos) {
            correlated = true;
            break;
        }
    }
    RegCloseKey(key);

    if (!correlated) {
        details += "RETAINED: ";
        details += label;
        details += " (no live value references the audited installation path).\n";
        return true;
    }

    HKEY writable = nullptr;
    const LONG writable_open = RegOpenKeyExW(root, path, 0, KEY_ALL_ACCESS | view, &writable);
    if (writable_open != ERROR_SUCCESS) {
        details += "RETAINED: ";
        details += label;
        details += " (Registry key could not be reopened for deletion).\n";
        return true;
    }
    const LONG tree_result = RegDeleteTreeW(writable, nullptr);
    RegCloseKey(writable);
    if (tree_result != ERROR_SUCCESS && tree_result != ERROR_FILE_NOT_FOUND) {
        details += "RETAINED: ";
        details += label;
        details += " (key contents could not be removed).\n";
        return true;
    }
    const LONG key_result = RegDeleteKeyExW(root, path, view, 0);
    if (key_result != ERROR_SUCCESS && key_result != ERROR_FILE_NOT_FOUND) {
        details += "RETAINED: ";
        details += label;
        details += " (key could not be removed).\n";
        return true;
    }
    details += "REMOVED: ";
    details += label;
    details += " (live path correlation passed).\n";
    return true;
}

} // namespace

bool force_cleanup_verified_traces(
    const std::string& install_directory_utf8,
    std::string& details,
    std::string& error)
{
    try {
        details.clear();
        error.clear();
        if (install_directory_utf8.empty()) {
            error = "The original audited installation path is unavailable. Cleanup is blocked.";
            return false;
        }
        const int required = MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, install_directory_utf8.c_str(),
            -1, nullptr, 0);
        if (required <= 1 || required > 32768) {
            error = "The audited installation path is not valid UTF-8.";
            return false;
        }
        std::wstring expected_install(static_cast<std::size_t>(required), L'\0');
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                install_directory_utf8.c_str(), -1,
                expected_install.data(), required) == 0) {
            error = "The audited installation path could not be decoded.";
            return false;
        }
        expected_install.resize(static_cast<std::size_t>(required - 1));

        if (!is_process_elevated()) {
            error = "Force Cleanup requires UltraViewer Remover to be started with administrator privileges under the same Windows account. No cleanup was performed.";
            return false;
        }
        if (has_running_ultraviewer_process()) {
            error = "UltraViewer, its service, or its uninstaller is still running, or the process list could not be read. Close the vendor wizard and retry.";
            return false;
        }
        if (has_remaining_vendor_uninstaller(expected_install)) {
            error = "UltraViewer application files or its vendor uninstaller are still present. Finish the vendor uninstall successfully before force cleanup.";
            return false;
        }

        // The service is handled before its installation folder. It is deleted
        // only when the exact service ImagePath, signed binary and ProductName
        // all match the install directory captured by the pre-uninstall audit.
        const bool service_is_gone =
            remove_verified_ultraviewer_service(expected_install, details);

        const std::array<std::pair<const wchar_t*, const wchar_t*>, 3> data_roots{{
            {L"APPDATA", L"Current-user Roaming AppData"},
            {L"LOCALAPPDATA", L"Current-user Local AppData"},
            {L"PROGRAMDATA", L"ProgramData"}
        }};
        for (const auto& [variable, label] : data_roots) {
            remove_exact_product_directory(environment_path(variable), label, details);
        }

        const std::array<std::pair<const wchar_t*, const wchar_t*>, 3> install_roots{{
            {L"ProgramW6432", L"64-bit Program Files"},
            {L"ProgramFiles", L"Program Files"},
            {L"ProgramFiles(x86)", L"Program Files (x86)"}
        }};
        if (service_is_gone) {
            for (const auto& [variable, label] : install_roots) {
                remove_exact_product_directory(environment_path(variable), label, details);
            }
        } else {
            details += "RETAINED: Program Files installation folders because UltraViewService still exists or could not be verified.\n";
        }

        if (service_is_gone) delete_registry_key_if_path_correlates(
            HKEY_LOCAL_MACHINE, L"SOFTWARE\\UltraViewer", KEY_WOW64_64KEY,
            expected_install, "HKLM 64-bit UltraViewer key", details);
        if (service_is_gone) delete_registry_key_if_path_correlates(
            HKEY_LOCAL_MACHINE, L"SOFTWARE\\UltraViewer", KEY_WOW64_32KEY,
            expected_install, "HKLM 32-bit UltraViewer key", details);

        details += "\nRETAINED FOR SAFETY: HKCU UltraViewer_Desktop settings unless they can be correlated to the audited install; startup values and shortcuts whose executable ownership cannot be verified; Windows Error Reporting; unknown paths and other Windows user profiles.\n";
        details += "The exact product data folders above were removed only from the current account's known AppData roots and the machine ProgramData root.\n";
        return true;
    }
    catch (const std::exception&) {
        error = "An unexpected error occurred during force cleanup.";
        return false;
    }
}

} // namespace uvr::core
