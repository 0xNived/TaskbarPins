#pragma once

#include <filesystem>

namespace app_paths {

std::filesystem::path DataRoot();
std::filesystem::path ProfilesRoot();
std::filesystem::path PinnedShortcuts();

}
