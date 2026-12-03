#include "TaskbarState.h"

#include "AppPaths.h"
#include "SnapshotFile.h"
#include "TaskbarNotify.h"

#include <windows.h>

#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr wchar_t kTaskbandKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Taskband";
constexpr std::uint32_t kMaxBlobSize = 32 * 1024 * 1024;

class RegistryKey {
public:
    explicit RegistryKey(REGSAM access) {
        auto status = RegOpenKeyExW(HKEY_CURRENT_USER, kTaskbandKey, 0, access,
                                    &key_);
        if (status != ERROR_SUCCESS) {
            throw std::runtime_error("Taskbar data is unavailable");
        }
    }

    ~RegistryKey() {
        if (key_) {
            RegCloseKey(key_);
        }
    }

    RegistryKey(const RegistryKey&) = delete;
    RegistryKey& operator=(const RegistryKey&) = delete;

    operator HKEY() const { return key_; }

private:
    HKEY key_ = nullptr;
};

class PinListLock {
public:
    PinListLock() {
        mutex_ = CreateMutexW(nullptr, FALSE, L"TaskbarPinListMutex");
        if (!mutex_) {
            throw std::runtime_error("Could not open the taskbar lock");
        }
        auto wait = WaitForSingleObject(mutex_, 5000);
        acquired_ = wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED;
        if (!acquired_) {
            CloseHandle(mutex_);
            mutex_ = nullptr;
            throw std::runtime_error("The taskbar is busy");
        }
    }

    ~PinListLock() {
        if (acquired_) {
            ReleaseMutex(mutex_);
        }
        if (mutex_) {
            CloseHandle(mutex_);
        }
    }

    PinListLock(const PinListLock&) = delete;
    PinListLock& operator=(const PinListLock&) = delete;

private:
    HANDLE mutex_ = nullptr;
    bool acquired_ = false;
};

std::vector<std::uint8_t> ReadBinary(HKEY key, const wchar_t* name,
                                     bool missingIsEmpty = false) {
    DWORD type = 0;
    DWORD size = 0;
    auto status = RegQueryValueExW(key, name, nullptr, &type, nullptr, &size);
    if (status == ERROR_FILE_NOT_FOUND && missingIsEmpty) {
        return {};
    }
    if (status != ERROR_SUCCESS || type != REG_BINARY || size > kMaxBlobSize) {
        throw std::runtime_error("Taskbar pin data is invalid");
    }

    std::vector<std::uint8_t> value(size);
    if (size && RegQueryValueExW(key, name, nullptr, &type, value.data(),
                                &size) != ERROR_SUCCESS) {
        throw std::runtime_error("Taskbar pin data could not be read");
    }
    return value;
}

DWORD ReadDword(HKEY key, const wchar_t* name, DWORD fallback) {
    DWORD type = 0;
    DWORD size = sizeof(DWORD);
    DWORD value = fallback;
    if (RegQueryValueExW(key, name, nullptr, &type,
                        reinterpret_cast<BYTE*>(&value), &size) !=
            ERROR_SUCCESS ||
        type != REG_DWORD) {
        return fallback;
    }
    return value;
}

snapshot_file::Snapshot ReadLiveState() {
    RegistryKey key(KEY_QUERY_VALUE);
    return {ReadBinary(key, L"Favorites"),
            ReadBinary(key, L"FavoritesResolve", true),
            ReadDword(key, L"FavoritesVersion", 3)};
}

void CopyDirectory(const fs::path& source, const fs::path& destination) {
    fs::create_directories(destination);
    if (!fs::exists(source)) {
        return;
    }
    fs::copy(source, destination,
             fs::copy_options::recursive | fs::copy_options::overwrite_existing);
}

void ReplaceShortcuts(const fs::path& source) {
    auto destination = app_paths::PinnedShortcuts();
    fs::create_directories(destination);
    for (const auto& entry : fs::directory_iterator(destination)) {
        fs::remove_all(entry.path());
    }
    CopyDirectory(source, destination);
}

void SetBinary(HKEY key, const wchar_t* name,
               const std::vector<std::uint8_t>& value) {
    auto status = RegSetValueExW(key, name, 0, REG_BINARY, value.data(),
                                 static_cast<DWORD>(value.size()));
    if (status != ERROR_SUCCESS) {
        throw std::runtime_error("Taskbar pin data could not be saved");
    }
}

void SetDword(HKEY key, const wchar_t* name, DWORD value) {
    if (RegSetValueExW(key, name, 0, REG_DWORD,
                       reinterpret_cast<const BYTE*>(&value),
                       sizeof(value)) != ERROR_SUCCESS) {
        throw std::runtime_error("Taskbar metadata could not be saved");
    }
}

void WriteLiveState(const snapshot_file::Snapshot& snapshot) {
    RegistryKey key(KEY_QUERY_VALUE | KEY_SET_VALUE);
    auto changes = ReadDword(key, L"FavoritesChanges", 0) + 1;
    SetBinary(key, L"FavoritesResolve", snapshot.resolve);
    SetBinary(key, L"Favorites", snapshot.favorites);
    SetDword(key, L"FavoritesVersion", snapshot.version);
    SetDword(key, L"FavoritesChanges", changes);
}

void CaptureUnchecked(const fs::path& destination) {
    fs::create_directories(destination);
    snapshot_file::Write(destination / L"taskband.dat", ReadLiveState());
    CopyDirectory(app_paths::PinnedShortcuts(), destination / L"shortcuts");
}

void ApplyUnchecked(const fs::path& source) {
    if (!fs::is_directory(source / L"shortcuts")) {
        throw std::runtime_error("Snapshot shortcuts are missing");
    }
    auto snapshot = snapshot_file::Read(source / L"taskband.dat");
    ReplaceShortcuts(source / L"shortcuts");
    WriteLiveState(snapshot);
    taskbar_notify::Refresh();
}

std::wstring ErrorText(const std::exception& error) {
    auto length = MultiByteToWideChar(CP_UTF8, 0, error.what(), -1, nullptr, 0);
    std::wstring text(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, error.what(), -1, text.data(), length);
    if (!text.empty()) {
        text.pop_back();
    }
    return text;
}

}

namespace taskbar_state {

Result Capture(const fs::path& destination) {
    try {
        PinListLock lock;
        auto staging = fs::path(destination.wstring() + L".tmp");
        auto previous = fs::path(destination.wstring() + L".old");
        if (!fs::exists(destination) && fs::exists(previous)) {
            fs::rename(previous, destination);
        }
        fs::remove_all(staging);
        CaptureUnchecked(staging);
        fs::remove_all(previous);
        if (fs::exists(destination)) {
            fs::rename(destination, previous);
        }
        try {
            fs::rename(staging, destination);
        } catch (...) {
            if (!fs::exists(destination) && fs::exists(previous)) {
                fs::rename(previous, destination);
            }
            throw;
        }
        std::error_code ignored;
        fs::remove_all(previous, ignored);
        return {true, {}};
    } catch (const std::exception& error) {
        std::error_code ignored;
        fs::remove_all(fs::path(destination.wstring() + L".tmp"), ignored);
        return {false, ErrorText(error)};
    }
}

Result Restore(const fs::path& source) {
    try {
        snapshot_file::Read(source / L"taskband.dat");
        if (!taskbar_notify::Available()) {
            throw std::runtime_error(
                "This Windows build does not expose the taskbar refresh window");
        }
        PinListLock lock;

        auto backup = app_paths::DataRoot() / L"LastBackup";
        auto staging = app_paths::DataRoot() / L"LastBackup.tmp";
        fs::remove_all(staging);
        CaptureUnchecked(staging);
        fs::remove_all(backup);
        fs::rename(staging, backup);

        try {
            ApplyUnchecked(source);
        } catch (...) {
            ApplyUnchecked(backup);
            throw;
        }
        return {true, {}};
    } catch (const std::exception& error) {
        return {false, ErrorText(error)};
    }
}

}
