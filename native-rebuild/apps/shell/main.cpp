#include <windows.h>
#include <shlobj.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "apps/shell/desktop_application.h"

namespace {
#pragma pack(push, 1)
struct IcoDir { std::uint16_t reserved, type, count; };
struct IcoEntry {
    std::uint8_t width, height, colors, reserved;
    std::uint16_t planes, bitCount;
    std::uint32_t bytes, offset;
};
struct BmpInfo {
    std::uint32_t size;
    std::int32_t width, height;
    std::uint16_t planes, bitCount;
    std::uint32_t compression, imageSize;
    std::int32_t xppm, yppm;
    std::uint32_t colors, important;
};
#pragma pack(pop)

void AppendBlankIcon(std::vector<std::uint8_t>& file, int side, int index) {
    const std::uint32_t xorBytes = static_cast<std::uint32_t>(side * side * 4);
    const std::uint32_t andStride = static_cast<std::uint32_t>(((side + 31) / 32) * 4);
    const std::uint32_t andBytes = andStride * static_cast<std::uint32_t>(side);
    IcoEntry entry{};
    entry.width = static_cast<std::uint8_t>(side);
    entry.height = static_cast<std::uint8_t>(side);
    entry.planes = 1;
    entry.bitCount = 32;
    entry.bytes = static_cast<std::uint32_t>(sizeof(BmpInfo)) + xorBytes + andBytes;
    entry.offset = static_cast<std::uint32_t>(file.size());
    std::memcpy(file.data() + sizeof(IcoDir) + static_cast<std::size_t>(index) * sizeof(IcoEntry), &entry, sizeof(entry));
    BmpInfo info{};
    info.size = sizeof(info);
    info.width = side;
    info.height = side * 2;
    info.planes = 1;
    info.bitCount = 32;
    info.imageSize = xorBytes;
    const auto at = file.size();
    file.resize(at + entry.bytes);
    std::memcpy(file.data() + at, &info, sizeof(info));
    std::memset(file.data() + at + sizeof(info) + xorBytes, 0xFF, andBytes);
}

std::wstring BlankArrowIcon() {
    PWSTR local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)) || !local) return {};
    std::wstring folder = std::wstring(local) + L"\\Lume";
    CoTaskMemFree(local);
    CreateDirectoryW(folder.c_str(), nullptr);
    const auto path = folder + L"\\no-shortcut-arrow.ico";
    IcoDir dir{0, 1, 2};
    std::vector<std::uint8_t> file(sizeof(dir) + sizeof(IcoEntry) * 2);
    std::memcpy(file.data(), &dir, sizeof(dir));
    AppendBlankIcon(file, 16, 0);
    AppendBlankIcon(file, 32, 1);
    HANDLE out = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) return {};
    DWORD written = 0;
    const BOOL ok = WriteFile(out, file.data(), static_cast<DWORD>(file.size()), &written, nullptr);
    CloseHandle(out);
    return ok && written == file.size() ? path : std::wstring{};
}

bool ShellIconValue(HKEY root, const std::wstring& path, bool& changed) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Icons",
            0, nullptr, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) return false;
    wchar_t current[MAX_PATH]{};
    DWORD size = sizeof(current), type = 0;
    const auto read = RegQueryValueExW(key, L"29", nullptr, &type, reinterpret_cast<BYTE*>(current), &size);
    const bool same = read == ERROR_SUCCESS && type == REG_SZ && path == current;
    bool wrote = same;
    if (!same) {
        wrote = RegSetValueExW(key, L"29", 0, REG_SZ, reinterpret_cast<const BYTE*>(path.c_str()),
            static_cast<DWORD>((path.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
        if (wrote) changed = true;
    }
    RegCloseKey(key);
    return wrote;
}

void DeleteIconCache() {
    PWSTR local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)) || !local) return;
    const std::wstring pattern = std::wstring(local) + L"\\Microsoft\\Windows\\Explorer\\iconcache*";
    CoTaskMemFree(local);
    WIN32_FIND_DATAW found{};
    const HANDLE search = FindFirstFileW(pattern.c_str(), &found);
    if (search == INVALID_HANDLE_VALUE) return;
    const auto directory = pattern.substr(0, pattern.find_last_of(L'\\') + 1);
    do {
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            DeleteFileW((directory + found.cFileName).c_str());
    } while (FindNextFileW(search, &found));
    FindClose(search);
}

void RestartExplorer() {
    wchar_t kill[] = L"taskkill.exe /F /IM explorer.exe";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, kill, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 10000);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    DeleteIconCache();
    for (int i = 0; i < 40 && !FindWindowW(L"Shell_TrayWnd", nullptr); ++i) Sleep(100);
    if (FindWindowW(L"Shell_TrayWnd", nullptr)) return;
    wchar_t start[] = L"explorer.exe";
    STARTUPINFOW si2{sizeof(si2)};
    PROCESS_INFORMATION pi2{};
    if (CreateProcessW(nullptr, start, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si2, &pi2)) {
        CloseHandle(pi2.hProcess);
        CloseHandle(pi2.hThread);
    }
    for (int i = 0; i < 40 && !FindWindowW(L"Shell_TrayWnd", nullptr); ++i) Sleep(100);
}

// Desktop shortcut arrows are the shell overlay (icon 29), not part of the
// organizer's own bitmaps. A blank overlay removes them from the desktop.
void HideDesktopShortcutArrows() {
    const auto path = BlankArrowIcon();
    if (path.empty()) return;
    bool changed = false;
    ShellIconValue(HKEY_CURRENT_USER, path, changed);
    ShellIconValue(HKEY_LOCAL_MACHINE, path, changed);
    if (!changed) return;
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSH, nullptr, nullptr);
    RestartExplorer();
}
}

int RunShell(int argc, wchar_t** argv) {
    (void)argc; (void)argv;
#ifdef LUME_NATIVE_TESTING
    return 0;
#else
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HideDesktopShortcutArrows();
    return RunDesktopApplication(GetModuleHandleW(nullptr));
#endif
}
#ifndef LUME_NATIVE_TESTING
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) { return RunShell(0,nullptr); }
#endif
