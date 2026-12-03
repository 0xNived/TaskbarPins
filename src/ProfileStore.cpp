#include "ProfileStore.h"

#include "AppPaths.h"

#include <windows.h>
#include <objbase.h>

#include <algorithm>
#include <cwctype>
#include <stdexcept>

namespace fs = std::filesystem;

namespace {

constexpr wchar_t kAppKey[] = L"Software\\TaskbarPins";
constexpr wchar_t kProfilesKey[] = L"Software\\TaskbarPins\\Profiles";

std::wstring Trim(std::wstring value) {
    auto visible = [](wchar_t character) { return !std::iswspace(character); };
    auto first = std::find_if(value.begin(), value.end(), visible);
    auto last = std::find_if(value.rbegin(), value.rend(), visible).base();
    return first < last ? std::wstring(first, last) : std::wstring();
}

bool SameText(const std::wstring& left, const std::wstring& right) {
    return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) ==
           CSTR_EQUAL;
}

std::wstring ReadString(HKEY root, const std::wstring& keyPath,
                        const wchar_t* valueName) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, keyPath.c_str(), 0, KEY_QUERY_VALUE, &key) !=
        ERROR_SUCCESS) {
        return {};
    }

    DWORD type = 0;
    DWORD bytes = 0;
    auto status = RegQueryValueExW(key, valueName, nullptr, &type, nullptr,
                                   &bytes);
    if (status != ERROR_SUCCESS || type != REG_SZ || bytes < sizeof(wchar_t)) {
        RegCloseKey(key);
        return {};
    }

    std::wstring value(bytes / sizeof(wchar_t), L'\0');
    status = RegQueryValueExW(key, valueName, nullptr, &type,
                              reinterpret_cast<BYTE*>(value.data()), &bytes);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS) {
        return {};
    }
    value.resize(wcsnlen(value.c_str(), value.size()));
    return value;
}

void WriteString(const std::wstring& keyPath, const wchar_t* valueName,
                 const std::wstring& value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, keyPath.c_str(), 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        throw std::runtime_error("Profile settings could not be opened");
    }
    auto bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    auto status = RegSetValueExW(key, valueName, 0, REG_SZ,
                                 reinterpret_cast<const BYTE*>(value.c_str()),
                                 bytes);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS) {
        throw std::runtime_error("Profile settings could not be saved");
    }
}

std::wstring ProfileKey(const std::wstring& id) {
    return std::wstring(kProfilesKey) + L"\\" + id;
}

std::wstring NewId() {
    GUID id{};
    if (FAILED(CoCreateGuid(&id))) {
        throw std::runtime_error("Profile ID could not be created");
    }
    wchar_t value[39]{};
    StringFromGUID2(id, value, ARRAYSIZE(value));
    return value;
}

std::wstring ErrorText(const std::exception& error) {
    auto size = MultiByteToWideChar(CP_UTF8, 0, error.what(), -1, nullptr, 0);
    std::wstring text(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, error.what(), -1, text.data(), size);
    if (!text.empty()) {
        text.pop_back();
    }
    return text;
}

}

std::vector<Profile> ProfileStore::List() const {
    std::vector<Profile> profiles;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kProfilesKey, 0,
                      KEY_ENUMERATE_SUB_KEYS, &key) != ERROR_SUCCESS) {
        return profiles;
    }

    for (DWORD index = 0;; ++index) {
        wchar_t id[64]{};
        DWORD length = ARRAYSIZE(id);
        auto status = RegEnumKeyExW(key, index, id, &length, nullptr, nullptr,
                                    nullptr, nullptr);
        if (status == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (status != ERROR_SUCCESS) {
            continue;
        }
        auto name = ReadString(HKEY_CURRENT_USER, ProfileKey(id), L"Name");
        if (!name.empty()) {
            profiles.push_back(
                {id, std::move(name), app_paths::ProfilesRoot() / id});
        }
    }
    RegCloseKey(key);

    std::sort(profiles.begin(), profiles.end(), [](const auto& left,
                                                   const auto& right) {
        return CompareStringOrdinal(left.name.c_str(), -1, right.name.c_str(),
                                    -1, TRUE) == CSTR_LESS_THAN;
    });
    return profiles;
}

std::optional<Profile> ProfileStore::Active() const {
    auto activeId = ReadString(HKEY_CURRENT_USER, kAppKey, L"ActiveProfile");
    auto profiles = List();
    auto found = std::find_if(profiles.begin(), profiles.end(),
                              [&](const auto& profile) {
                                  return SameText(profile.id, activeId);
                              });
    return found == profiles.end() ? std::nullopt
                                   : std::optional<Profile>(*found);
}

taskbar_state::Result ProfileStore::ValidateName(
    const std::wstring& name, const std::wstring& ignoredId) const {
    auto trimmed = Trim(name);
    if (trimmed.empty() || trimmed.size() > 48) {
        return {false, L"Use a profile name between 1 and 48 characters."};
    }
    if (std::any_of(trimmed.begin(), trimmed.end(),
                    [](wchar_t value) { return std::iswcntrl(value); })) {
        return {false, L"The profile name contains an unsupported character."};
    }
    for (const auto& profile : List()) {
        if (!SameText(profile.id, ignoredId) && SameText(profile.name, trimmed)) {
            return {false, L"A profile with this name already exists."};
        }
    }
    return {true, {}};
}

taskbar_state::Result ProfileStore::Create(std::wstring name) {
    name = Trim(std::move(name));
    auto validation = ValidateName(name);
    if (!validation.ok) {
        return validation;
    }

    try {
        auto id = NewId();
        auto snapshot = app_paths::ProfilesRoot() / id;
        auto captured = taskbar_state::Capture(snapshot);
        if (!captured.ok) {
            return captured;
        }
        try {
            WriteString(ProfileKey(id), L"Name", name);
            SetActiveId(id);
        } catch (...) {
            std::error_code ignored;
            fs::remove_all(snapshot, ignored);
            throw;
        }
        return {true, {}};
    } catch (const std::exception& error) {
        return {false, ErrorText(error)};
    }
}

taskbar_state::Result ProfileStore::Update(const Profile& profile) {
    return taskbar_state::Capture(profile.snapshotPath);
}

taskbar_state::Result ProfileStore::Rename(const Profile& profile,
                                           std::wstring name) {
    name = Trim(std::move(name));
    auto validation = ValidateName(name, profile.id);
    if (!validation.ok) {
        return validation;
    }
    try {
        WriteString(ProfileKey(profile.id), L"Name", name);
        return {true, {}};
    } catch (const std::exception& error) {
        return {false, ErrorText(error)};
    }
}

taskbar_state::Result ProfileStore::Remove(const Profile& profile) {
    try {
        auto root = fs::weakly_canonical(app_paths::ProfilesRoot());
        auto target = fs::weakly_canonical(profile.snapshotPath);
        if (target.parent_path() != root) {
            return {false, L"The profile location is invalid."};
        }
        if (RegDeleteTreeW(HKEY_CURRENT_USER, ProfileKey(profile.id).c_str()) !=
                ERROR_SUCCESS &&
            RegDeleteKeyW(HKEY_CURRENT_USER, ProfileKey(profile.id).c_str()) !=
                ERROR_FILE_NOT_FOUND) {
            return {false, L"The profile could not be removed."};
        }
        fs::remove_all(target);
        auto active = Active();
        if (!active || SameText(active->id, profile.id)) {
            SetActiveId(L"");
        }
        return {true, {}};
    } catch (const std::exception& error) {
        return {false, ErrorText(error)};
    }
}

taskbar_state::Result ProfileStore::Activate(const Profile& profile) {
    auto result = taskbar_state::Restore(profile.snapshotPath);
    if (result.ok) {
        try {
            SetActiveId(profile.id);
        } catch (const std::exception& error) {
            return {false, ErrorText(error)};
        }
    }
    return result;
}

void ProfileStore::SetActiveId(const std::wstring& id) const {
    WriteString(kAppKey, L"ActiveProfile", id);
}
