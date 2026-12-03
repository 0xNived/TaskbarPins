#include "TaskbarNotify.h"

#include "AppPaths.h"

#include <windows.h>
#include <shlobj.h>

#include <stdexcept>

namespace {

HWND FindTaskSwitchWindow() {
    auto taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
    HWND taskSwitch = nullptr;
    if (!taskbar) {
        return nullptr;
    }

    EnumChildWindows(
        taskbar,
        [](HWND window, LPARAM output) {
            wchar_t className[64]{};
            GetClassNameW(window, className, ARRAYSIZE(className));
            if (wcscmp(className, L"MSTaskSwWClass") != 0) {
                return TRUE;
            }
            *reinterpret_cast<HWND*>(output) = window;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&taskSwitch));
    return taskSwitch;
}

}

namespace taskbar_notify {

bool Available() {
    return FindTaskSwitchWindow() != nullptr;
}

void Refresh() {
    auto taskSwitch = FindTaskSwitchWindow();
    if (!taskSwitch || !PostMessageW(taskSwitch, 0x446, 0, 0)) {
        throw std::runtime_error("This Windows build cannot refresh the taskbar");
    }
    auto shortcuts = app_paths::PinnedShortcuts().wstring();
    SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, shortcuts.c_str(), nullptr);
}

}
