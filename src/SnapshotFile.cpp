#include "SnapshotFile.h"

#include <array>
#include <fstream>
#include <stdexcept>

namespace {

constexpr std::array<char, 8> kMagic{'B', 'T', 'P', 'I', 'N', '0', '1', '\0'};
constexpr std::uint32_t kMaxBlobSize = 32 * 1024 * 1024;

void WriteBytes(std::ofstream& file, const void* data, std::size_t size) {
    file.write(static_cast<const char*>(data),
               static_cast<std::streamsize>(size));
    if (!file) {
        throw std::runtime_error("Snapshot could not be written");
    }
}

template <typename T>
T ReadValue(std::ifstream& file) {
    T value{};
    file.read(reinterpret_cast<char*>(&value), sizeof(value));
    if (!file) {
        throw std::runtime_error("Snapshot is incomplete");
    }
    return value;
}

}

namespace snapshot_file {

void Write(const std::filesystem::path& path, const Snapshot& snapshot) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        throw std::runtime_error("Snapshot file could not be created");
    }

    auto favoritesSize = static_cast<std::uint32_t>(snapshot.favorites.size());
    auto resolveSize = static_cast<std::uint32_t>(snapshot.resolve.size());
    WriteBytes(file, kMagic.data(), kMagic.size());
    WriteBytes(file, &favoritesSize, sizeof(favoritesSize));
    WriteBytes(file, &resolveSize, sizeof(resolveSize));
    WriteBytes(file, &snapshot.version, sizeof(snapshot.version));
    WriteBytes(file, snapshot.favorites.data(), snapshot.favorites.size());
    WriteBytes(file, snapshot.resolve.data(), snapshot.resolve.size());
}

Snapshot Read(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Snapshot is missing");
    }

    std::array<char, 8> magic{};
    file.read(magic.data(), magic.size());
    auto favoritesSize = ReadValue<std::uint32_t>(file);
    auto resolveSize = ReadValue<std::uint32_t>(file);
    auto version = ReadValue<std::uint32_t>(file);
    if (magic != kMagic || favoritesSize > kMaxBlobSize ||
        resolveSize > kMaxBlobSize) {
        throw std::runtime_error("Snapshot is not valid");
    }

    Snapshot snapshot;
    snapshot.version = version;
    snapshot.favorites.resize(favoritesSize);
    snapshot.resolve.resize(resolveSize);
    file.read(reinterpret_cast<char*>(snapshot.favorites.data()), favoritesSize);
    file.read(reinterpret_cast<char*>(snapshot.resolve.data()), resolveSize);
    if (!file) {
        throw std::runtime_error("Snapshot is incomplete");
    }
    return snapshot;
}

}
