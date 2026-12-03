#pragma once

#include "ProfileStore.h"

#include <windows.h>
#include <shellapi.h>

#include <unordered_map>

class TrayApp {
public:
    bool Start(HINSTANCE instance);
    int Run();

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message,
                                       WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);

    void AddTrayIcon();
    void RemoveTrayIcon();
    void ShowMenu();
    void RunCommand(UINT command);
    void SaveNewProfile();
    void UpdateActiveProfile();
    void RenameActiveProfile();
    void DeleteActiveProfile();
    void SwitchProfile(UINT command);
    void ShowResult(const taskbar_state::Result& result,
                    const wchar_t* successText = nullptr);

    HINSTANCE instance_ = nullptr;
    HWND window_ = nullptr;
    NOTIFYICONDATAW icon_{};
    UINT taskbarCreatedMessage_ = 0;
    ProfileStore profiles_;
    std::unordered_map<UINT, Profile> profileCommands_;
};
