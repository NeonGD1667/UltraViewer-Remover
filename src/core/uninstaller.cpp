#include "core/uninstaller.hpp"

#include <windows.h>
#include <shellapi.h>
#include <wintrust.h>
#include <softpub.h>
#include <winver.h>

#include <cwctype>
#include <cwchar>
#include <filesystem>
#include <string>
#include <vector>

namespace uvr::core {
namespace {

bool contains_case_insensitive(std::wstring value, std::wstring needle)
{
    for (auto& ch : value) ch = static_cast<wchar_t>(std::towlower(ch));
    for (auto& ch : needle) ch = static_cast<wchar_t>(std::towlower(ch));
    return value.find(needle) != std::wstring::npos;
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
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) {
        return false;
    }

    struct Translation { WORD language; WORD code_page; };
    Translation* translations = nullptr;
    UINT translation_bytes = 0;
    if (!VerQueryValueW(
            data.data(), L"\\VarFileInfo\\Translation",
            reinterpret_cast<void**>(&translations), &translation_bytes) ||
        translations == nullptr || translation_bytes < sizeof(Translation)) {
        return false;
    }

    const UINT count = translation_bytes / sizeof(Translation);
    for (UINT i = 0; i < count; ++i) {
        wchar_t query[96]{};
        swprintf_s(query, std::size(query),
                   L"\\StringFileInfo\\%04x%04x\\ProductName",
                   translations[i].language, translations[i].code_page);

        wchar_t* value = nullptr;
        UINT length = 0;
        if (VerQueryValueW(data.data(), query,
                           reinterpret_cast<void**>(&value), &length) &&
            value != nullptr && length > 1 &&
            contains_case_insensitive(value, L"UltraViewer")) {
            return true;
        }
    }
    return false;
}

bool is_inside_directory(
    const std::filesystem::path& child,
    const std::filesystem::path& parent)
{
    const auto relative = child.lexically_relative(parent);
    if (relative.empty() || relative.is_absolute()) return false;
    return *relative.begin() != L"..";
}

} // namespace

bool launch_verified_uninstaller(
    const std::string& install_directory_utf8,
    std::string& error)
{
    try {
        if (install_directory_utf8.empty()) {
            error = "The audited installation directory is empty.";
            return false;
        }
        const int required = MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, install_directory_utf8.c_str(),
            -1, nullptr, 0);
        if (required <= 1 || required > 32768) {
            error = "The installation path is not valid UTF-8.";
            return false;
        }
        std::wstring wide_path(static_cast<std::size_t>(required), L'\\0');
        if (MultiByteToWideChar(
                CP_UTF8, MB_ERR_INVALID_CHARS, install_directory_utf8.c_str(),
                -1, wide_path.data(), required) == 0) {
            error = "The installation path could not be decoded.";
            return false;
        }
        wide_path.resize(static_cast<std::size_t>(required - 1));
        std::error_code ec;
        const auto install = std::filesystem::canonical(wide_path, ec);
        if (ec || !std::filesystem::is_directory(install, ec) || ec) {
            error = "The audited installation directory no longer exists.";
            return false;
        }

        const auto uninstaller =
            std::filesystem::canonical(install / L"unins000.exe", ec);
        if (ec || !std::filesystem::is_regular_file(uninstaller, ec) || ec) {
            error = "The vendor uninstaller (unins000.exe) was not found.";
            return false;
        }

        if (!is_inside_directory(uninstaller, install) ||
            uninstaller.filename() != L"unins000.exe") {
            error = "The uninstaller failed the installation-boundary check.";
            return false;
        }

        if (!has_valid_signature(uninstaller)) {
            error = "The uninstaller does not have a valid Authenticode signature.";
            return false;
        }

        if (!has_ultraviewer_product_metadata(uninstaller)) {
            error = "The signed executable metadata does not identify UltraViewer.";
            return false;
        }

        SHELLEXECUTEINFOW execute{};
        execute.cbSize = sizeof(execute);
        execute.fMask = SEE_MASK_NOCLOSEPROCESS;
        execute.lpVerb = L"runas";
        execute.lpFile = uninstaller.c_str();
        execute.lpDirectory = install.c_str();
        execute.nShow = SW_SHOWNORMAL;

        if (!ShellExecuteExW(&execute)) {
            error = "Windows could not start the verified uninstaller (error " +
                    std::to_string(GetLastError()) + ").";
            return false;
        }

        if (execute.hProcess) CloseHandle(execute.hProcess);
        return true;
    }
    catch (const std::filesystem::filesystem_error&) {
        error = "The installation path could not be safely resolved.";
        return false;
    }
}

} // namespace uvr::core
