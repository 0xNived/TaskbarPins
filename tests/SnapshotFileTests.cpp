#include "../src/SnapshotFile.h"
#include "../src/TaskbarState.h"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>

namespace fs = std::filesystem;

bool SameDirectory(const fs::path& left, const fs::path& right) {
    for (const auto& entry : fs::recursive_directory_iterator(left)) {
        auto relative = fs::relative(entry.path(), left);
        auto other = right / relative;
        if (!fs::exists(other) || entry.is_directory() != fs::is_directory(other)) {
            return false;
        }
        if (entry.is_regular_file() && entry.file_size() != fs::file_size(other)) {
            return false;
        }
    }
    for (const auto& entry : fs::recursive_directory_iterator(right)) {
        if (!fs::exists(left / fs::relative(entry.path(), right))) {
            return false;
        }
    }
    return true;
}

int main(int argc, char** argv) {
    auto root = fs::temp_directory_path() /
                (L"TaskbarPinsTests-" + std::to_wstring(GetCurrentProcessId()));
    auto file = root / L"snapshot.dat";

    try {
        fs::create_directories(root);
        snapshot_file::Snapshot expected{{1, 2, 3, 4}, {8, 7, 6}, 3};
        snapshot_file::Write(file, expected);
        auto actual = snapshot_file::Read(file);
        if (actual.favorites != expected.favorites ||
            actual.resolve != expected.resolve ||
            actual.version != expected.version) {
            std::cerr << "Snapshot round trip failed\n";
            return 1;
        }

        snapshot_file::Snapshot emptyPins{{0xFF}, {}, 3};
        snapshot_file::Write(file, emptyPins);
        actual = snapshot_file::Read(file);
        if (actual.favorites != emptyPins.favorites ||
            !actual.resolve.empty() || actual.version != emptyPins.version) {
            std::cerr << "Empty pin snapshot round trip failed\n";
            return 1;
        }

        std::ofstream(file, std::ios::binary | std::ios::trunc).write("bad", 3);
        try {
            snapshot_file::Read(file);
            std::cerr << "Invalid snapshot was accepted\n";
            return 1;
        } catch (const std::exception&) {
        }

        auto live = root / L"live";
        auto firstCapture = taskbar_state::Capture(live);
        auto secondCapture = taskbar_state::Capture(live);
        if (!firstCapture.ok || !secondCapture.ok ||
            !fs::exists(live / L"taskband.dat") ||
            fs::exists(fs::path(live.wstring() + L".tmp")) ||
            fs::exists(fs::path(live.wstring() + L".old"))) {
            std::wcerr << L"Live capture failed: "
                       << (firstCapture.ok ? secondCapture.message
                                           : firstCapture.message)
                       << L'\n';
            return 1;
        }

        if (argc == 2 && std::string_view(argv[1]) == "--restore-current") {
            auto restored = taskbar_state::Restore(live);
            auto after = root / L"after";
            auto capturedAfterRestore = taskbar_state::Capture(after);
            auto beforeState = snapshot_file::Read(live / L"taskband.dat");
            auto afterState = snapshot_file::Read(after / L"taskband.dat");
            if (!restored.ok || !capturedAfterRestore.ok ||
                beforeState.favorites != afterState.favorites ||
                beforeState.resolve != afterState.resolve ||
                beforeState.version != afterState.version ||
                !SameDirectory(live / L"shortcuts", after / L"shortcuts")) {
                std::wcerr << L"Current-layout restore test failed: "
                           << restored.message << L'\n';
                return 1;
            }
        }

        fs::remove_all(root);
        std::cout << "Snapshot and capture tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::error_code ignored;
        fs::remove_all(root, ignored);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
