#include "ArchiveUnpacker.h"

#include <algorithm>

#include "../archive/VideoMemory.h"

namespace {

bool save(const QImage& image, const std::string& path) {
    if (!image.save(QString::fromStdString(path), "PNG")) {
        std::cout << "[ERROR] Cannot write " << path << '\n';
        return false;
    }
    std::cout << "[INFO] Saved " << path << '\n';
    return true;
}

/// For the few textures whose palette comes from another file.
const Archive::Entry& greyscale() {
    static const Archive::Entry palette = [] {
        Archive::Entry entry{Archive::Palette, 0, 256, 1, Bytes(512)};
        for (unsigned i = 1; i < 256; ++i) {
            const unsigned level = i / 8, value = level | level << 5 | level << 10 | 0x8000;
            entry.data[i * 2] = value & 0xff;
            entry.data[i * 2 + 1] = value >> 8;
        }
        return entry;
    }();
    return palette;
}

} // namespace

ArchiveUnpacker::ArchiveUnpacker(std::string filename) : Unpacker(filename) {}

int ArchiveUnpacker::unpack() {
    const auto archive = Archive::parse(Archive::readFile(filename));
    if (!archive) {
        std::cout << "[ERROR] " << filename << " is not a valid archive\n";
        return 1;
    }

    bool saved = true;
    int textures = 0, screens = 0, musics = 0;

    // Textures usually alternate with their palette, but some files store
    // several textures in a row, then their palettes in the same order.
    std::vector<const Archive::Entry*> pictures, palettes;
    const auto flush = [&] {
        for (std::size_t i = 0; i < pictures.size(); ++i) {
            const Archive::Entry& palette =
                palettes.empty() ? greyscale() : *palettes[std::min(i, palettes.size() - 1)];
            saved &= save(VideoMemory::picture(*pictures[i], palette),
                          filename + ".texture." + std::to_string(textures++) + ".png");
        }
        pictures.clear();
        palettes.clear();
    };

    for (const Archive::Entry& entry : archive->entries) {
        if (entry.isTexture()) {
            if (!palettes.empty()) flush();
            pictures.push_back(&entry);
        } else if (entry.isPalette()) {
            palettes.push_back(&entry);
        } else if (entry.isScreen()) {
            saved &= save(VideoMemory::screen(entry.data), filename + ".screen." + std::to_string(screens++) + ".png");
        } else if (entry.type == Archive::Music) {
            const std::string path = filename + ".music." + std::to_string(musics++) + ".mp3";
            std::ofstream file(path, std::ios::binary);
            file.write(reinterpret_cast<const char*>(entry.data.data()), entry.data.size());
            saved &= static_cast<bool>(file);
            std::cout << "[INFO] Saved " << path << '\n';
        }
    }
    flush();
    return saved ? 0 : 1;
}

std::string ArchiveUnpacker::getName() {
    return "ArchiveUnpacker";
}
