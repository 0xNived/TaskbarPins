#pragma once

#include <filesystem>
#include <string>

namespace taskbar_state {

struct Result {
    bool ok;
    std::wstring message;
};

Result Capture(const std::filesystem::path& destination);
Result Restore(const std::filesystem::path& source);

}
