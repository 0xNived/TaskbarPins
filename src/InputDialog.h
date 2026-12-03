#pragma once

#include <windows.h>

#include <optional>
#include <string>

std::optional<std::wstring> AskProfileName(HWND owner,
                                           const std::wstring& title,
                                           const std::wstring& prompt,
                                           const std::wstring& initial = {});
