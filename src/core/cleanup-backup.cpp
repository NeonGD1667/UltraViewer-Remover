#include "core/cleanup-backup.hpp"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <exception>
#include <system_error>

namespace uvr::core {
namespace {

std::wstring get_environment_path(const wchar_t* name)
{
    const DWORD required = GetEnvironmentVariableW(name, nullptr, 0);
    if (required == 0 || required > 32768) return {};
    std::wstring value(required, L'\0');
    const DWORD written = GetEnvironmentVariableW(name, value.data(), required);
    if (written == 0 || written >= required) return {};
    value.resize(written);
    return value;
}

bool run_reg_export(
    const std::wstring& key,
    const std::filesystem::path& output,
    const wchar_t* view,
    std::wstring& error
)
{
    wchar_t system_directory[MAX_PATH]{};
    const UINT length = GetSystemDirectoryW(system_directory, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        error = L"Could not resolve the Windows System32 directory.";
        return false;
    }

    const std::filesystem::path reg_exe =
        std::filesystem::path(system_directory) / L"reg.exe";
    std::wstring command =
        L"\"" + reg_exe.wstring() + L"\" export \"" + key +
        L"\" \"" + output.wstring() + L"\" /y /reg:" + view;

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process{};

    if (!CreateProcessW(
            reg_exe.c_str(), command.data(), nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
        error = L"Could not start the Windows Registry export utility.";
        return false;
    }

    CloseHandle(process.hThread);
    const DWORD wait = WaitForSingleObject(process.hProcess, 15000);
    DWORD exit_code = ERROR_GEN_FAILURE;
    if (wait == WAIT_OBJECT_0) {
        GetExitCodeProcess(process.hProcess, &exit_code);
    } else {
        TerminateProcess(process.hProcess, ERROR_TIMEOUT);
        WaitForSingleObject(process.hProcess, 2000);
    }
    CloseHandle(process.hProcess);

    std::error_code ec;
    if (wait != WAIT_OBJECT_0 || exit_code != 0 ||
        !std::filesystem::is_regular_file(output, ec) || ec) {
        std::filesystem::remove(output, ec);
        error = L"Registry export failed for one exact key.";
        return false;
    }
    return true;
}

struct RegistryTarget {
    std::wstring key;
    const wchar_t* view;
};

} // namespace

bool create_registry_backup(
    const std::vector<CleanupCandidate>& candidates,
    std::string& backup_directory,
    std::string& error
)
{
    try {
        const auto local_app_data = get_environment_path(L"LOCALAPPDATA");
        if (local_app_data.empty()) {
            error = "LOCALAPPDATA is unavailable; backup cannot be created.";
            return false;
        }

        SYSTEMTIME now{};
        GetLocalTime(&now);
        const auto two_digits = [](unsigned value) {
            return std::wstring(value < 10 ? L"0" : L"") + std::to_wstring(value);
        };
        const std::wstring timestamp =
            std::to_wstring(now.wYear) + two_digits(now.wMonth) +
            two_digits(now.wDay) + L"-" + two_digits(now.wHour) +
            two_digits(now.wMinute) + two_digits(now.wSecond) +
            L"-" + std::to_wstring(GetCurrentProcessId()) +
            L"-" + std::to_wstring(GetTickCount64());

        const auto backup_root =
            std::filesystem::path(local_app_data) /
            L"UltraViewerRemover" / L"Backups" / timestamp;
        std::error_code ec;
        std::filesystem::create_directories(backup_root, ec);
        if (ec) {
            error = "Could not create the local backup directory.";
            return false;
        }

        std::vector<RegistryTarget> targets;
        targets.push_back({L"HKLM\\SOFTWARE\\UltraViewer", L"64"});
        targets.push_back({L"HKLM\\SOFTWARE\\UltraViewer", L"32"});
        targets.push_back({L"HKCU\\Software\\VB and VBA Program Settings\\UltraViewer_Desktop", L"64"});
        targets.push_back({L"HKCU\\Software\\VB and VBA Program Settings\\UltraViewer_Desktop", L"32"});
        targets.push_back({L"HKLM\\SYSTEM\\CurrentControlSet\\Services\\UltraViewService", L"64"});
        targets.push_back({L"HKLM\\SYSTEM\\CurrentControlSet\\Services\\UltraViewService", L"32"});

        // Include the exact uninstall registrations discovered by the audit.
        for (const auto& candidate : candidates) {
            if (candidate.kind != CleanupTargetKind::RegistryKey) continue;
            const std::string& target = candidate.exact_target;
            const auto suffix = target.rfind(" (");
            if (suffix == std::string::npos || target.size() < suffix + 3) continue;
            const std::string view_text = target.substr(suffix + 2, target.size() - suffix - 3);
            const wchar_t* view = view_text == "32-bit" ? L"32" : L"64";
            const std::string key_text = target.substr(0, suffix);
            const auto slash = key_text.find('\\');
            if (slash == std::string::npos) continue;
            const std::string root = key_text.substr(0, slash);
            if (root != "HKEY_LOCAL_MACHINE" && root != "HKEY_CURRENT_USER") continue;

            const int needed = MultiByteToWideChar(
                CP_UTF8, MB_ERR_INVALID_CHARS, key_text.c_str(),
                static_cast<int>(key_text.size()), nullptr, 0);
            if (needed <= 0 || needed > 32768) continue;
            std::wstring wide_key(static_cast<std::size_t>(needed), L'\0');
            if (MultiByteToWideChar(
                    CP_UTF8, MB_ERR_INVALID_CHARS, key_text.c_str(),
                    static_cast<int>(key_text.size()), wide_key.data(), needed) != needed)
                continue;
            const auto root_end = wide_key.find(L'\\');
            if (root_end == std::wstring::npos) continue;
            wide_key.replace(0, root_end, root == "HKEY_LOCAL_MACHINE" ? L"HKLM" : L"HKCU");
            targets.push_back({std::move(wide_key), view});
        }

        // De-duplicate exact key + view pairs.
        std::vector<RegistryTarget> unique;
        for (const auto& target : targets) {
            bool exists = false;
            for (const auto& item : unique) {
                if (item.key == target.key && std::wstring(item.view) == target.view) {
                    exists = true;
                    break;
                }
            }
            if (!exists) unique.push_back(target);
        }

        std::ofstream manifest(backup_root / L"manifest.txt", std::ios::binary);
        if (!manifest) {
            error = "Could not create the backup manifest.";
            return false;
        }
        manifest << "UltraViewer Remover Registry Backup\n"
                 << "Created before launching the vendor uninstaller.\n"
                 << "Only exact product-related Registry keys are exported.\n\n";

        std::size_t exported = 0;
        std::size_t file_index = 0;
        for (const auto& target : unique) {
            ++file_index;
            const std::wstring filename =
                std::wstring(L"registry-") + (file_index < 10 ? L"0" : L"") +
                std::to_wstring(file_index) + L".reg";
            std::wstring export_error;
            if (run_reg_export(
                    target.key, backup_root / filename, target.view, export_error)) {
                ++exported;
                manifest << "EXPORTED: " << file_index << "\n";
            } else {
                manifest << "NOT PRESENT / NOT EXPORTED: " << file_index << "\n";
            }
        }
        manifest << "\nExported key count: " << exported << "\n";
        manifest.close();

        if (exported == 0) {
            std::filesystem::remove_all(backup_root, ec);
            error = "No Registry keys could be exported. Removal was aborted.";
            return false;
        }

        const auto path_utf8 = backup_root.u8string();
        backup_directory.assign(
            reinterpret_cast<const char*>(path_utf8.data()),
            path_utf8.size()
        );
        return true;
    }
    catch (const std::exception&) {
        error = "An unexpected error occurred while creating the Registry backup.";
        return false;
    }
}

} // namespace uvr::core
