#include "MapUnpacker.h"

#include <filesystem>

#include "../archive/VideoMemory.h"

namespace {
constexpr std::size_t PICTURE = 256 * 128;
constexpr std::size_t PALETTE = 0x800;
constexpr std::size_t MAP = PICTURE * 2 + PALETTE;
} // namespace

MapUnpacker::MapUnpacker(std::string filename) : Unpacker(filename) {}

std::vector<std::array<QImage, 2>> MapUnpacker::read(const Bytes& file) {
    std::vector<std::array<QImage, 2>> maps;
    for (std::size_t offset = 0; offset + MAP <= file.size(); offset += MAP) {
        const auto start = file.begin() + static_cast<std::ptrdiff_t>(offset);
        const Archive::Entry palette{Archive::Palette, 0, 16, 1, Bytes(start + PICTURE * 2, start + PICTURE * 2 + 32)};
        const auto picture = [&](std::size_t level) {
            const Archive::Entry texture{Archive::Texture, 0, 64, 256,
                                         Bytes(start + PICTURE * level, start + PICTURE * (level + 1))};
            return VideoMemory::picture(texture, palette);
        };
        maps.push_back({picture(0), picture(1)});
    }
    return maps;
}

int MapUnpacker::unpack() {
    const auto maps = read(Archive::readFile(filename));
    if (maps.empty()) {
        std::cout << "[ERROR] No map found in " << filename << '\n';
        return 1;
    }
    const std::string directory = filename + "_pngs/";
    std::filesystem::create_directory(directory);
    bool saved = true;
    for (std::size_t i = 0; i < maps.size(); ++i) {
        const std::string name = directory + std::to_string(i);
        saved &= maps[i][0].save(QString::fromStdString(name + ".png"));
        if (maps[i][1] != maps[i][0]) saved &= maps[i][1].save(QString::fromStdString(name + ".upper.png"));
    }
    std::cout << "[INFO] Saved " << maps.size() << " maps in " << directory << '\n';
    return saved ? 0 : 1;
}

std::string MapUnpacker::getName() {
    return "MapUnpacker";
}
