#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include "platform/windows/organizer/shell_context_menu.h"
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <objbase.h>

namespace lume::platform::windows {
namespace {
constexpr UINT kFirstCommand = 1;
constexpr UINT kShellLastCommand = 0x6FFF;
constexpr UINT kRemoveCommand = 0x7000;
constexpr wchar_t kMenuProp[] = L"LumeFileContextMenu";

struct Apartment {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    bool owned = hr == S_OK;
    ~Apartment() { if (owned) CoUninitialize(); }
    bool ok() const { return SUCCEEDED(hr); }
};

struct ShellRelease {
    std::vector<PIDLIST_ABSOLUTE> pidls;
    std::vector<IShellFolder*> folders;
    ~ShellRelease() {
        for (auto* folder : folders) if (folder) folder->Release();
        for (auto pidl : pidls) if (pidl) ILFree(pidl);
    }
};

struct ParsedItem {
    PIDLIST_ABSOLUTE parentId = nullptr;
    PCUITEMID_CHILD child = nullptr;
    IShellFolder* folder = nullptr;
    std::wstring directory;
};

// Forwards owner-draw and cascading-menu messages while the shell menu is open.
// The organizer window procedure does not speak IContextMenu, so without this
// "发送到" and other owner-drawn entries paint blank.
struct MenuBridge {
    HWND hwnd = nullptr;
    WNDPROC previous = nullptr;
    IContextMenu2* menu2 = nullptr;
    IContextMenu3* menu3 = nullptr;

    MenuBridge(HWND owner, IContextMenu* menu) : hwnd(owner) {
        if (!owner || !menu) return;
        menu->QueryInterface(IID_PPV_ARGS(&menu3));
        if (!menu3) menu->QueryInterface(IID_PPV_ARGS(&menu2));
        if (!menu2 && !menu3) return;
        SetPropW(hwnd, kMenuProp, this);
        previous = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
            hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(Proc)));
    }
    ~MenuBridge() {
        if (hwnd && previous && IsWindow(hwnd) &&
            reinterpret_cast<WNDPROC>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC)) == Proc)
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(previous));
        if (hwnd) RemovePropW(hwnd, kMenuProp);
        if (menu3) menu3->Release();
        if (menu2) menu2->Release();
    }
    static LRESULT CALLBACK Proc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<MenuBridge*>(GetPropW(hwnd, kMenuProp));
        if (!self || !self->previous) return DefWindowProcW(hwnd, message, w, l);
        if (message == WM_INITMENUPOPUP || message == WM_DRAWITEM ||
            message == WM_MEASUREITEM || message == WM_MENUCHAR) {
            LRESULT result = 0;
            if (self->menu3 && SUCCEEDED(self->menu3->HandleMenuMsg2(message, w, l, &result)))
                return result;
            if (self->menu2 && SUCCEEDED(self->menu2->HandleMenuMsg(message, w, l))) {
                if (message == WM_DRAWITEM || message == WM_MEASUREITEM) return TRUE;
                if (message == WM_MENUCHAR) return MAKELRESULT(0, MNC_CLOSE);
                return 0;
            }
        }
        return CallWindowProcW(self->previous, hwnd, message, w, l);
    }
};

// A no-activate layered widget does not become foreground on its own, and
// TrackPopupMenu then closes immediately. Joining the foreground thread makes
// the right-click count as the user's foreground action.
struct ForegroundClaim {
    DWORD other = 0;
    bool attached = false;
    explicit ForegroundClaim(HWND owner) {
        const HWND foreground = GetForegroundWindow();
        const DWORD foregroundThread = foreground ? GetWindowThreadProcessId(foreground, nullptr) : 0;
        const DWORD self = GetCurrentThreadId();
        if (foregroundThread && foregroundThread != self)
            attached = AttachThreadInput(foregroundThread, self, TRUE) != FALSE;
        other = foregroundThread;
        SetForegroundWindow(owner);
    }
    ~ForegroundClaim() {
        if (attached) AttachThreadInput(other, GetCurrentThreadId(), FALSE);
    }
};

bool SameParent(const ParsedItem& item, const ParsedItem& anchor) {
    return item.parentId && anchor.parentId && ILIsEqual(item.parentId, anchor.parentId);
}

// A .lnk with no file target is a shell location (此电脑, 回收站, 控制面板).
// Its menu is the location's own menu, not the shortcut file's menu.
bool NamespaceLinkTarget(const std::wstring& path, PIDLIST_ABSOLUTE& absolute) {
    if (path.size() < 5 || _wcsicmp(path.c_str() + path.size() - 4, L".lnk") != 0) return false;
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) || !link)
        return false;
    struct Release { IShellLinkW* value; ~Release() { if (value) value->Release(); } } release{link};
    IPersistFile* file = nullptr;
    if (FAILED(link->QueryInterface(IID_PPV_ARGS(&file))) || !file) return false;
    struct ReleaseFile { IPersistFile* value; ~ReleaseFile() { if (value) value->Release(); } } releaseFile{file};
    if (FAILED(file->Load(path.c_str(), STGM_READ))) return false;
    wchar_t target[MAX_PATH]{};
    if (SUCCEEDED(link->GetPath(target, MAX_PATH, nullptr, SLGP_RAWPATH)) && target[0]) return false;
    return SUCCEEDED(link->GetIDList(&absolute)) && absolute;
}

bool Windows11() {
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW version{};
    version.dwOSVersionInfoSize = sizeof(version);
    if (const auto ntdll = GetModuleHandleW(L"ntdll.dll"))
        if (const auto get = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion")))
            if (get(&version) == 0) return version.dwBuildNumber >= 22000;
    return false;
}

// TrackPopupMenu follows the app theme. Windows 11 menus use the app setting,
// not the wallpaper.
void ApplyMenuTheme() {
    DWORD light = 1, size = sizeof(light);
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS) {
        RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, nullptr, reinterpret_cast<BYTE*>(&light), &size);
        RegCloseKey(key);
    }
    const auto theme = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!theme) return;
    using SetMode = int(WINAPI*)(int);
    using Flush = void(WINAPI*)();
    const auto set = reinterpret_cast<SetMode>(GetProcAddress(theme, MAKEINTRESOURCEA(135)));
    const auto flush = reinterpret_cast<Flush>(GetProcAddress(theme, MAKEINTRESOURCEA(136)));
    if (set) set(light ? 3 : 2); // ForceLight / ForceDark
    if (flush) flush();
    FreeLibrary(theme);
}

std::wstring MenuLabel(HMENU menu, UINT index) {
    wchar_t text[160]{};
    MENUITEMINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_STRING;
    info.dwTypeData = text;
    info.cch = 159;
    if (!GetMenuItemInfoW(menu, index, TRUE, &info)) return {};
    std::wstring label;
    for (const wchar_t* p = text; *p; ++p) if (*p != L'&') label.push_back(*p);
    while (!label.empty() && (label.back() == L' ' || label.back() == L'.')) label.pop_back();
    return label;
}

bool ShortLabel(const std::wstring& label) {
    static const wchar_t* labels[] = {
        L"打开", L"Open", L"打开方式", L"Open with", L"共享", L"Share",
        L"剪切", L"Cut", L"复制", L"Copy", L"粘贴", L"Paste",
        L"重命名", L"Rename", L"删除", L"Delete", L"属性", L"Properties",
        L"清空回收站", L"Empty Recycle Bin", L"管理", L"Manage",
        L"以管理员身份运行", L"Run as administrator",
        L"固定到快速访问", L"Pin to Quick access",
        L"从快速访问取消固定", L"Unpin from Quick access",
        L"压缩为 ZIP 文件", L"Compress to ZIP file"
    };
    for (const auto* item : labels) if (label == item) return true;
    return false;
}

bool ShortVerb(IContextMenu* menu, UINT id) {
    if (id < kFirstCommand || id > kShellLastCommand) return false;
    wchar_t verb[96]{};
    if (FAILED(menu->GetCommandString(id - kFirstCommand, GCS_VERBW, nullptr,
            reinterpret_cast<CHAR*>(verb), 96)) || !verb[0]) return false;
    for (auto* p = verb; *p; ++p) if (*p >= L'A' && *p <= L'Z') *p = static_cast<wchar_t>(*p - L'A' + L'a');
    static const wchar_t* verbs[] = {
        L"open", L"openas", L"cut", L"copy", L"paste", L"rename", L"delete",
        L"properties", L"empty", L"runas", L"pintohome", L"unpintohome",
        L"pintostartscreen", L"restore", L"explore", L"windows.modernshare",
        L"windows.share", L"windows.compressto", L"windows.compresstozipfile"
    };
    for (const auto* item : verbs) if (wcscmp(verb, item) == 0) return true;
    return false;
}

bool KeepCompactItem(IContextMenu* menu, HMENU popup, UINT index) {
    MENUITEMINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_FTYPE | MIIM_ID | MIIM_SUBMENU;
    if (!GetMenuItemInfoW(popup, index, TRUE, &info)) return false;
    if (info.fType & MFT_SEPARATOR) return false;
    const auto label = MenuLabel(popup, index);
    if (ShortLabel(label)) return true;
    if (info.hSubMenu) return false;
    return ShortVerb(menu, info.wID);
}

void CollapseSeparators(HMENU menu) {
    bool previous = true;
    for (int i = 0; i < GetMenuItemCount(menu);) {
        MENUITEMINFOW info{};
        info.cbSize = sizeof(info);
        info.fMask = MIIM_FTYPE;
        if (!GetMenuItemInfoW(menu, static_cast<UINT>(i), TRUE, &info)) break;
        const bool separator = (info.fType & MFT_SEPARATOR) != 0;
        if (separator && previous) { DeleteMenu(menu, static_cast<UINT>(i), MF_BYPOSITION); continue; }
        previous = separator;
        ++i;
    }
    const int count = GetMenuItemCount(menu);
    if (count <= 0) return;
    MENUITEMINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_FTYPE;
    if (GetMenuItemInfoW(menu, static_cast<UINT>(count - 1), TRUE, &info) && (info.fType & MFT_SEPARATOR))
        DeleteMenu(menu, static_cast<UINT>(count - 1), MF_BYPOSITION);
}

constexpr UINT kMoreCommand = 0x7001;

void AppendOrganizerCommands(HMENU menu, bool more) {
    if (GetMenuItemCount(menu) > 0) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    if (more) {
        AppendMenuW(menu, MF_STRING, kMoreCommand, L"显示更多选项");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    AppendMenuW(menu, MF_STRING, kRemoveCommand, L"移出收纳");
}

int Track(HWND owner, HMENU menu, POINT screen) {
    ForegroundClaim claim(owner);
    const int chosen = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
        screen.x, screen.y, owner, nullptr);
    PostMessageW(owner, WM_NULL, 0, 0);
    return chosen;
}
}

FileContextResult ShowFileContextMenu(HWND owner, POINT screen, const std::vector<std::wstring>& paths) {
    FileContextResult result;
    if (!owner || paths.empty()) return result;
    Apartment apartment;
    if (!apartment.ok()) return result;
    ApplyMenuTheme();

    ShellRelease release;
    std::vector<ParsedItem> parsed;
    parsed.reserve(paths.size());
    for (const auto& path : paths) {
        if (path.empty()) continue;
        PIDLIST_ABSOLUTE absolute = nullptr;
        bool namespaceTarget = false;
        if (NamespaceLinkTarget(path, absolute)) namespaceTarget = true;
        else if (FAILED(SHParseDisplayName(path.c_str(), nullptr, &absolute, 0, nullptr)) || !absolute)
            continue;
        release.pidls.push_back(absolute);
        IShellFolder* folder = nullptr;
        PCUITEMID_CHILD child = nullptr;
        if (FAILED(SHBindToParent(absolute, IID_PPV_ARGS(&folder), &child)) || !folder || !child) {
            if (folder) folder->Release();
            continue;
        }
        release.folders.push_back(folder);
        PIDLIST_ABSOLUTE parentId = ILClone(absolute);
        if (!parentId || !ILRemoveLastID(parentId)) {
            if (parentId) ILFree(parentId);
            continue;
        }
        release.pidls.push_back(parentId);
        const auto slash = namespaceTarget ? std::wstring::npos : path.find_last_of(L"\\/");
        parsed.push_back(ParsedItem{
            parentId, child, folder,
            slash == std::wstring::npos ? std::wstring{} : path.substr(0, slash)});
    }
    if (parsed.empty()) return result;

    const ParsedItem& anchor = parsed.front();
    std::vector<PCUITEMID_CHILD> children;
    children.push_back(anchor.child);
    for (std::size_t i = 1; i < parsed.size(); ++i)
        if (SameParent(parsed[i], anchor)) children.push_back(parsed[i].child);

    IContextMenu* menu = nullptr;
    const HRESULT created = anchor.folder->GetUIObjectOf(
        owner, static_cast<UINT>(children.size()), children.data(),
        IID_IContextMenu, nullptr, reinterpret_cast<void**>(&menu));
    if (FAILED(created) || !menu) return result;

    HMENU popup = CreatePopupMenu();
    if (!popup) {
        menu->Release();
        return result;
    }
    UINT flags = CMF_NORMAL | CMF_EXPLORE;
    if (GetKeyState(VK_SHIFT) < 0) flags |= CMF_EXTENDEDVERBS;
    const HRESULT queried = menu->QueryContextMenu(popup, 0, kFirstCommand, kShellLastCommand, flags);
    if (FAILED(queried)) {
        DestroyMenu(popup);
        menu->Release();
        return result;
    }
    const bool compact = Windows11() && GetKeyState(VK_SHIFT) >= 0;
    HMENU shown = popup;
    HMENU brief = nullptr;
    if (compact) {
        brief = CreatePopupMenu();
        if (brief && SUCCEEDED(menu->QueryContextMenu(brief, 0, kFirstCommand, kShellLastCommand, flags))) {
            for (int i = GetMenuItemCount(brief) - 1; i >= 0; --i)
                if (!KeepCompactItem(menu, brief, static_cast<UINT>(i)))
                    DeleteMenu(brief, static_cast<UINT>(i), MF_BYPOSITION);
            CollapseSeparators(brief);
            if (GetMenuItemCount(brief) > 0) {
                AppendOrganizerCommands(brief, true);
                shown = brief;
            }
        }
    }
    AppendOrganizerCommands(popup, false);

    MenuBridge bridge(owner, menu);
    int chosen = Track(owner, shown, screen);
    if (chosen == static_cast<int>(kMoreCommand) && brief) {
        DestroyMenu(brief);
        brief = nullptr;
        DestroyMenu(popup);
        popup = CreatePopupMenu();
        if (!popup || FAILED(menu->QueryContextMenu(popup, 0, kFirstCommand, kShellLastCommand, flags))) {
            if (popup) DestroyMenu(popup);
            menu->Release();
            result.action = FileContextAction::Closed;
            return result;
        }
        AppendOrganizerCommands(popup, false);
        chosen = Track(owner, popup, screen);
    }
    if (brief) DestroyMenu(brief);
    if (chosen == static_cast<int>(kRemoveCommand)) {
        DestroyMenu(popup);
        menu->Release();
        result.action = FileContextAction::RemoveFromOrganizer;
        return result;
    }
    result.action = FileContextAction::Closed;
    if (chosen >= static_cast<int>(kFirstCommand) && chosen <= static_cast<int>(kShellLastCommand)) {
        const auto offset = static_cast<UINT>(chosen) - kFirstCommand;
        CMINVOKECOMMANDINFOEX info{};
        info.cbSize = sizeof(info);
        info.fMask = CMIC_MASK_UNICODE | CMIC_MASK_PTINVOKE;
        if (GetKeyState(VK_CONTROL) < 0) info.fMask |= CMIC_MASK_CONTROL_DOWN;
        if (GetKeyState(VK_SHIFT) < 0) info.fMask |= CMIC_MASK_SHIFT_DOWN;
        info.hwnd = owner;
        info.lpVerb = MAKEINTRESOURCEA(offset);
        info.lpVerbW = MAKEINTRESOURCEW(offset);
        info.nShow = SW_SHOWNORMAL;
        info.ptInvoke = screen;
        if (!anchor.directory.empty()) info.lpDirectoryW = anchor.directory.c_str();
        result.invoked = SUCCEEDED(menu->InvokeCommand(reinterpret_cast<LPCMINVOKECOMMANDINFO>(&info)));
    }
    DestroyMenu(popup);
    menu->Release();
    return result;
}
}
