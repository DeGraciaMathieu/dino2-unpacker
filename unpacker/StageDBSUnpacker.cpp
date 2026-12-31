#include "StageDBSUnpacker.h"

#include <filesystem>
#include <iomanip>
#include <sstream>

#include "../archive/Lzss.h"
#include "../archive/VideoMemory.h"

namespace {

// Pieces are 16x16 pixels, stored with a border of one pixel on each side.
constexpr int PIECE = 16;
constexpr int STORED_PIECE = PIECE + 2;
constexpr std::size_t PIECE_SIZE = STORED_PIECE * STORED_PIECE * 2;
constexpr std::uint16_t OPAQUE = 0x8000;

/// The list starts with a count, then has a column, a row and a distance.
void drawPieces(const Bytes& list, const Bytes& pixels, StageDBSUnpacker::Background& background) {
    const std::size_t count = list.size() < 4 ? 0 : readU32(list, 0);
    if (count == 0 || list.size() < 4 + count * 4 || pixels.size() < count * PIECE_SIZE) return;

    background.overlay = QImage(StageDBSUnpacker::WIDTH, StageDBSUnpacker::HEIGHT, QImage::Format_ARGB32);
    background.overlay.fill(0);
    background.depth = QImage(StageDBSUnpacker::WIDTH, StageDBSUnpacker::HEIGHT, QImage::Format_Grayscale16);
    background.depth.fill(0);

    for (std::size_t piece = 0; piece < count; ++piece) {
        const int left = list[4 + piece * 4] * PIECE;
        const int top = list[5 + piece * 4] * PIECE;
        const std::uint16_t distance = readU16(list, 6 + piece * 4);
        if (left >= StageDBSUnpacker::WIDTH || top >= StageDBSUnpacker::HEIGHT) continue;
        for (int y = 0; y < PIECE; ++y) {
            auto* depth = reinterpret_cast<std::uint16_t*>(background.depth.scanLine(top + y));
            for (int x = 0; x < PIECE; ++x) {
                const std::size_t pixel = (y + 1) * STORED_PIECE + x + 1;
                const std::uint16_t value = readU16(pixels, piece * PIECE_SIZE + pixel * 2);
                if (!(value & OPAQUE)) continue;
                background.overlay.setPixel(left + x, top + y, VideoMemory::colour(value));
                depth[left + x] = distance;
            }
        }
    }
}

} // namespace

StageDBSUnpacker::StageDBSUnpacker(std::string filename) : Unpacker(filename) {}

std::vector<StageDBSUnpacker::Background> StageDBSUnpacker::read(const Bytes& file) {
    std::vector<Background> backgrounds;
    std::size_t offset = 0;
    while (const auto archive = Archive::parse(file, offset)) {
        const auto& entries = archive->entries;
        if (entries.size() >= 2) {
            Background background;
            background.jpeg = entries[1].data;
            if (entries.size() == 4 && entries[3].type == Archive::Data) {
                Bytes pixels;
                if (Lzss::decompress(entries[3].data, pixels)) {
                    drawPieces(entries[0].data, pixels, background);
                }
            } else if (entries.size() == 4 && entries[3].type == Archive::PackedOverlay) {
                background.sprites =
                    VideoMemory::linear(entries[3].data, entries[3].width * 2, entries[3].height, entries[2].data);
            }
            backgrounds.push_back(std::move(background));
        }
        offset = archive->end;
    }
    return backgrounds;
}

int StageDBSUnpacker::unpack() {
    const std::vector<Background> backgrounds = read(Archive::readFile(filename));
    if (backgrounds.empty()) {
        std::cout << "[ERROR] No background found in " << filename << '\n';
        return 1;
    }

    const std::string directory = filename + "_jpgs/";
    std::filesystem::create_directory(directory);
    bool saved = true;
    for (std::size_t i = 0; i < backgrounds.size(); ++i) {
        const Background& background = backgrounds[i];
        std::ostringstream name;
        name << directory << std::setfill('0') << std::setw(2) << i;

        std::ofstream jpeg(name.str() + ".jpg", std::ios::binary);
        jpeg.write(reinterpret_cast<const char*>(background.jpeg.data()), background.jpeg.size());
        saved &= static_cast<bool>(jpeg);
        if (!background.overlay.isNull()) {
            saved &= background.overlay.save(QString::fromStdString(name.str() + ".overlay.png"));
            saved &= background.depth.save(QString::fromStdString(name.str() + ".depth.png"));
        }
        if (!background.sprites.isNull()) {
            saved &= background.sprites.save(QString::fromStdString(name.str() + ".sprites.png"));
        }
        std::cout << "[INFO] Saved " << name.str() << ".jpg\n";
    }
    return saved ? 0 : 1;
}

std::string StageDBSUnpacker::getName() {
    return "StageDBSUnpacker";
}
