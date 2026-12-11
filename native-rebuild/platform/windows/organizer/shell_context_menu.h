#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace lume::platform::windows {
// Result of showing the Explorer menu for organizer icons.
// Unavailable: the shell menu could not be built; the caller keeps CLDK's menu.
// Closed: the Windows menu was shown. invoked is true when a shell verb ran.
// RemoveFromOrganizer: the user chose the extra "移出收纳" command.
enum class FileContextAction { Unavailable, Closed, RemoveFromOrganizer };
struct FileContextResult {
    FileContextAction action = FileContextAction::Unavailable;
    bool invoked = false;
};

// Explorer's own context menu for the files, folders, or shortcuts under the
// pointer. The first path is the icon that was clicked; further paths are the
// current selection and are included only when they live in the same folder.
// Call on the organizer UI thread. Returns when the menu and any verb it
// started have returned.
FileContextResult ShowFileContextMenu(HWND owner, POINT screen, const std::vector<std::wstring>& paths);
}
