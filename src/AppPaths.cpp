#include "AppPaths.h"

#include <windows.h>
#include <shlobj.h>

#include <stdexcept>

namespace {

std::filesystem::path KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR value = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &value))) {
        throw std::runtime_error("Windows folder is unavailable");
    }

    std::filesystem::path path(value);
    CoTaskMemFree(value);
    return path;
}

}

namespace app_paths {

std::filesystem::path DataRoot() {
    return KnownFolder(FOLDERID_LocalAppData) / L"TaskbarPins";
}

std::filesystem::path ProfilesRoot() {
    return DataRoot() / L"Profiles";
}

std::filesystem::path PinnedShortcuts() {
    return KnownFolder(FOLDERID_RoamingAppData) /
           L"Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar";
}

}
