#pragma once

#include <filesystem>
#include <cstdint>
#include <vector>

namespace snapshot_file {

struct Snapshot {
    std::vector<std::uint8_t> favorites;
    std::vector<std::uint8_t> resolve;
    std::uint32_t version = 3;
};

Snapshot Read(const std::filesystem::path& path);
void Write(const std::filesystem::path& path, const Snapshot& snapshot);

}
