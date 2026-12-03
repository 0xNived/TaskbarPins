#include "InputDialog.h"

#include "resource.h"

namespace {

struct DialogState {
    const std::wstring& title;
    const std::wstring& prompt;
    const std::wstring& initial;
    std::optional<std::wstring> value;
};

INT_PTR CALLBACK DialogProc(HWND dialog, UINT message, WPARAM wParam,
                            LPARAM lParam) {
    if (message == WM_INITDIALOG) {
        auto state = reinterpret_cast<DialogState*>(lParam);
        SetWindowLongPtrW(dialog, DWLP_USER,
                          reinterpret_cast<LONG_PTR>(state));
        SetWindowTextW(dialog, state->title.c_str());
        SetDlgItemTextW(dialog, IDC_PROFILE_PROMPT, state->prompt.c_str());
        SetDlgItemTextW(dialog, IDC_PROFILE_NAME, state->initial.c_str());
        SendDlgItemMessageW(dialog, IDC_PROFILE_NAME, EM_SETSEL, 0, -1);
        return TRUE;
    }

    if (message != WM_COMMAND) {
        return FALSE;
    }

    auto command = LOWORD(wParam);
    if (command == IDCANCEL) {
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    }
    if (command != IDOK) {
        return FALSE;
    }

    auto state = reinterpret_cast<DialogState*>(
        GetWindowLongPtrW(dialog, DWLP_USER));
    auto length = GetWindowTextLengthW(GetDlgItem(dialog, IDC_PROFILE_NAME));
    std::wstring value(static_cast<std::size_t>(length + 1), L'\0');
    GetDlgItemTextW(dialog, IDC_PROFILE_NAME, value.data(), length + 1);
    value.resize(static_cast<std::size_t>(length));
    state->value = std::move(value);
    EndDialog(dialog, IDOK);
    return TRUE;
}

}

std::optional<std::wstring> AskProfileName(HWND owner,
                                           const std::wstring& title,
                                           const std::wstring& prompt,
                                           const std::wstring& initial) {
    DialogState state{title, prompt, initial, std::nullopt};
    auto result = DialogBoxParamW(GetModuleHandleW(nullptr),
                                  MAKEINTRESOURCEW(IDD_PROFILE_NAME), owner,
                                  DialogProc,
                                  reinterpret_cast<LPARAM>(&state));
    return result == IDOK ? std::move(state.value) : std::nullopt;
}
