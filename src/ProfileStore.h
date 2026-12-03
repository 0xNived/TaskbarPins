#pragma once

#include "TaskbarState.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

struct Profile {
    std::wstring id;
    std::wstring name;
    std::filesystem::path snapshotPath;
};

class ProfileStore {
public:
    std::vector<Profile> List() const;
    std::optional<Profile> Active() const;

    taskbar_state::Result Create(std::wstring name);
    taskbar_state::Result Update(const Profile& profile);
    taskbar_state::Result Rename(const Profile& profile, std::wstring name);
    taskbar_state::Result Remove(const Profile& profile);
    taskbar_state::Result Activate(const Profile& profile);

private:
    taskbar_state::Result ValidateName(const std::wstring& name,
                                       const std::wstring& ignoredId = {}) const;
    void SetActiveId(const std::wstring& id) const;
};
