#include "TrayApp.h"

#include "InputDialog.h"
#include "resource.h"

#include <commctrl.h>

namespace {

constexpr wchar_t kWindowClass[] = L"TaskbarPins.TrayWindow";
constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kTrayId = 1;
constexpr UINT kFirstProfileCommand = 1000;
constexpr UINT kSaveProfile = 2001;
constexpr UINT kUpdateProfile = 2002;
constexpr UINT kRenameProfile = 2003;
constexpr UINT kDeleteProfile = 2004;
constexpr UINT kExit = 2099;

bool SameText(const std::wstring& left, const std::wstring& right) {
    return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) ==
           CSTR_EQUAL;
}

}

bool TrayApp::Start(HINSTANCE instance) {
    instance_ = instance;
    taskbarCreatedMessage_ = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW windowClass{sizeof(windowClass)};
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = static_cast<HICON>(LoadImageW(
        instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 0, 0,
        LR_DEFAULTSIZE | LR_SHARED));
    windowClass.hIconSm = static_cast<HICON>(LoadImageW(
        instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
        LR_SHARED));
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&windowClass) &&
        GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    window_ = CreateWindowExW(0, kWindowClass, L"TaskbarPins", 0, 0, 0, 0,
                              0, HWND_MESSAGE, nullptr, instance, this);
    if (!window_) {
        return false;
    }
    AddTrayIcon();
    return true;
}

int TrayApp::Run() {
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}

LRESULT CALLBACK TrayApp::WindowProc(HWND window, UINT message, WPARAM wParam,
                                     LPARAM lParam) {
    TrayApp* app = nullptr;
    if (message == WM_NCCREATE) {
        auto create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = static_cast<TrayApp*>(create->lpCreateParams);
        app->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(app));
    } else {
        app = reinterpret_cast<TrayApp*>(
            GetWindowLongPtrW(window, GWLP_USERDATA));
    }
    return app ? app->HandleMessage(message, wParam, lParam)
               : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT TrayApp::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == taskbarCreatedMessage_) {
        AddTrayIcon();
        return 0;
    }
    if (message == kTrayMessage) {
        auto event = LOWORD(lParam);
        if (event == WM_CONTEXTMENU || event == WM_RBUTTONUP ||
            event == NIN_SELECT || event == NIN_KEYSELECT) {
            ShowMenu();
        }
        return 0;
    }
    if (message == WM_COMMAND) {
        RunCommand(LOWORD(wParam));
        return 0;
    }
    if (message == WM_DESTROY) {
        RemoveTrayIcon();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window_, message, wParam, lParam);
}

void TrayApp::AddTrayIcon() {
    icon_ = {};
    icon_.cbSize = sizeof(icon_);
    icon_.hWnd = window_;
    icon_.uID = kTrayId;
    icon_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    icon_.uCallbackMessage = kTrayMessage;
    icon_.hIcon = static_cast<HICON>(LoadImageW(
        instance_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
        LR_SHARED));
    wcscpy_s(icon_.szTip, L"TaskbarPins");
    Shell_NotifyIconW(NIM_ADD, &icon_);
    icon_.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &icon_);
}

void TrayApp::RemoveTrayIcon() {
    if (icon_.hWnd) {
        Shell_NotifyIconW(NIM_DELETE, &icon_);
    }
}

void TrayApp::ShowMenu() {
    auto menu = CreatePopupMenu();
    if (!menu) {
        return;
    }

    profileCommands_.clear();
    auto active = profiles_.Active();
    auto allProfiles = profiles_.List();
    UINT command = kFirstProfileCommand;
    for (const auto& profile : allProfiles) {
        auto flags = MF_STRING;
        if (active && SameText(active->id, profile.id)) {
            flags |= MF_CHECKED;
        }
        AppendMenuW(menu, flags, command, profile.name.c_str());
        profileCommands_.emplace(command++, profile);
    }
    if (allProfiles.empty()) {
        AppendMenuW(menu, MF_STRING | MF_DISABLED, 0, L"No profiles yet");
    }

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kSaveProfile, L"&New profile...");
    AppendMenuW(menu, active ? MF_STRING : MF_STRING | MF_DISABLED,
                kUpdateProfile, L"&Update profile");
    AppendMenuW(menu, active ? MF_STRING : MF_STRING | MF_DISABLED,
                kRenameProfile, L"&Rename profile...");
    AppendMenuW(menu, active ? MF_STRING : MF_STRING | MF_DISABLED,
                kDeleteProfile, L"&Delete profile...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kExit, L"E&xit");

    POINT cursor{};
    GetCursorPos(&cursor);
    SetForegroundWindow(window_);
    auto selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                   cursor.x, cursor.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (selected) {
        RunCommand(selected);
    }
}

void TrayApp::RunCommand(UINT command) {
    if (profileCommands_.contains(command)) {
        SwitchProfile(command);
    } else if (command == kSaveProfile) {
        SaveNewProfile();
    } else if (command == kUpdateProfile) {
        UpdateActiveProfile();
    } else if (command == kRenameProfile) {
        RenameActiveProfile();
    } else if (command == kDeleteProfile) {
        DeleteActiveProfile();
    } else if (command == kExit) {
        DestroyWindow(window_);
    }
}

void TrayApp::SaveNewProfile() {
    auto name = AskProfileName(window_, L"New profile", L"Profile name");
    if (name) {
        ShowResult(profiles_.Create(std::move(*name)), L"Profile saved.");
    }
}

void TrayApp::UpdateActiveProfile() {
    auto active = profiles_.Active();
    if (!active) {
        return;
    }
    auto answer = MessageBoxW(window_, L"Replace this profile with the current pins?",
                              L"Update profile", MB_OKCANCEL | MB_ICONQUESTION);
    if (answer == IDOK) {
        ShowResult(profiles_.Update(*active), L"Profile updated.");
    }
}

void TrayApp::RenameActiveProfile() {
    auto active = profiles_.Active();
    if (!active) {
        return;
    }
    auto name = AskProfileName(window_, L"Rename profile", L"Profile name",
                               active->name);
    if (name) {
        ShowResult(profiles_.Rename(*active, std::move(*name)));
    }
}

void TrayApp::DeleteActiveProfile() {
    auto active = profiles_.Active();
    if (!active) {
        return;
    }
    auto text = L"Delete “" + active->name + L"”?\n\nYour current pins will not change.";
    auto answer = MessageBoxW(window_, text.c_str(), L"Delete profile",
                              MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2);
    if (answer == IDOK) {
        ShowResult(profiles_.Remove(*active), L"Profile deleted.");
    }
}

void TrayApp::SwitchProfile(UINT command) {
    auto profile = profileCommands_.find(command);
    if (profile == profileCommands_.end()) {
        return;
    }
    ShowResult(profiles_.Activate(profile->second));
}

void TrayApp::ShowResult(const taskbar_state::Result& result,
                         const wchar_t* successText) {
    if (!result.ok) {
        MessageBoxW(window_, result.message.c_str(), L"TaskbarPins",
                    MB_OK | MB_ICONERROR);
    } else if (successText) {
        MessageBoxW(window_, successText, L"TaskbarPins",
                    MB_OK | MB_ICONINFORMATION);
    }
}
