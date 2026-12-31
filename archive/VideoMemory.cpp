#include "VideoMemory.h"

#include <algorithm>

namespace {

// Textures are cut in tiles of 64x32 bytes, one per 0x800-byte sector.
constexpr int TILE_WIDTH = 64;
constexpr int TILE_HEIGHT = 32;
constexpr std::size_t TILE = TILE_WIDTH * TILE_HEIGHT;

/// Calls back with the position of each stored row of 64 bytes.
template <typename Callback>
void eachTileRow(const Archive::Entry& texture, Callback callback) {
    const int columns = std::max(1, texture.width * 2 / TILE_WIDTH);
    for (std::size_t tile = 0; (tile + 1) * TILE <= texture.data.size(); ++tile) {
        const int x = static_cast<int>(tile % columns) * TILE_WIDTH;
        const int y = static_cast<int>(tile / columns) * TILE_HEIGHT;
        for (int row = 0; row < TILE_HEIGHT && y + row < texture.height; ++row) {
            callback(x, y + row, &texture.data[tile * TILE + row * TILE_WIDTH]);
        }
    }
}

} // namespace

VideoMemory::VideoMemory() : memory(WIDTH * HEIGHT), written(WIDTH * HEIGHT) {}

void VideoMemory::upload(const Archive& archive) {
    for (const Archive::Entry& entry : archive.entries) upload(entry);
}

void VideoMemory::upload(const Archive::Entry& entry) {
    const int left = static_cast<int>(entry.address & 0xffff) * 2;
    const int top = static_cast<int>(entry.address >> 16);
    const auto copy = [&](int x, int y, const std::uint8_t* source, int size) {
        if (top + y >= HEIGHT || left + x >= WIDTH) return;
        size = std::min(size, WIDTH - left - x);
        const std::size_t target = static_cast<std::size_t>(top + y) * WIDTH + left + x;
        std::copy(source, source + size, memory.begin() + target);
        std::fill_n(written.begin() + target, size, true);
    };

    if (entry.isTexture()) {
        eachTileRow(entry, [&](int x, int y, const std::uint8_t* row) { copy(x, y, row, TILE_WIDTH); });
    } else if (entry.isPalette()) {
        const std::size_t size = entry.width * 2u;
        for (std::size_t y = 0; y < entry.height && (y + 1) * size <= entry.data.size(); ++y) {
            copy(0, static_cast<int>(y), &entry.data[y * size], static_cast<int>(size));
        }
    }
}

bool VideoMemory::contains(std::uint16_t page, std::uint16_t palette) const {
    const std::size_t row = (page & 0x10 ? 256u : 0u) * WIDTH + (page & 0x0f) * 128u;
    const std::size_t colours = ((palette >> 6) & 0x1ffu) * WIDTH + (palette & 0x3f) * 32u;
    if (!written[colours]) return false;
    for (int y = 0; y < 256; ++y) {
        if (written[row + y * WIDTH]) return true;
    }
    return false;
}

QImage VideoMemory::page(std::uint16_t page, std::uint16_t palette) const {
    const int left = (page & 0x0f) * 128;
    const int top = page & 0x10 ? 256 : 0;
    const bool sixteenColours = ((page >> 7) & 3) == 0;
    const std::size_t colours = ((palette >> 6) & 0x1ffu) * WIDTH + (palette & 0x3f) * 32u;

    QImage image(256, 256, QImage::Format_ARGB32);
    for (int y = 0; y < 256; ++y) {
        for (int x = 0; x < 256; ++x) {
            const int column = left + (sixteenColours ? x / 2 : x);
            unsigned index = column < WIDTH ? memory[(top + y) * WIDTH + column] : 0;
            if (sixteenColours) index = x % 2 ? index >> 4 : index & 0x0f;
            const std::size_t colour_ = colours + index * 2;
            image.setPixel(x, y, colour_ + 1 < memory.size() ? colour(readU16(memory, colour_)) : 0);
        }
    }
    return image;
}

QImage VideoMemory::picture(const Archive::Entry& texture, const Archive::Entry& palette) {
    // Several small palettes can share an entry: only 256 colours or more
    // mean one byte per pixel.
    const bool sixteenColours = palette.data.size() < 512;
    const int pixelsPerByte = sixteenColours ? 2 : 1;
    QImage image(texture.width * 2 * pixelsPerByte, texture.height, QImage::Format_ARGB32);
    image.fill(0);

    const auto colourAt = [&](unsigned index) {
        return index * 2 + 1 < palette.data.size() ? colour(readU16(palette.data, index * 2)) : 0;
    };
    eachTileRow(texture, [&](int left, int y, const std::uint8_t* row) {
        for (int i = 0; i < TILE_WIDTH; ++i) {
            const int x = (left + i) * pixelsPerByte;
            if (x + pixelsPerByte > image.width()) break;
            if (sixteenColours) {
                image.setPixel(x, y, colourAt(row[i] & 0x0f));
                image.setPixel(x + 1, y, colourAt(row[i] >> 4));
            } else {
                image.setPixel(x, y, colourAt(row[i]));
            }
        }
    });
    return image;
}

QImage VideoMemory::linear(const Bytes& pixels, int width, int height, const Bytes& palette, std::size_t firstColour) {
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(0);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t pixel = static_cast<std::size_t>(y) * width + x;
            if (pixel >= pixels.size()) return image;
            const std::size_t index = (firstColour + pixels[pixel]) * 2;
            if (index + 1 < palette.size()) image.setPixel(x, y, colour(readU16(palette, index)));
        }
    }
    return image;
}

QImage VideoMemory::font(const Bytes& pixels) {
    constexpr int SIZE = 28, COLUMNS = 16, ROWS = 8;
    QImage image(COLUMNS * SIZE, ROWS * SIZE, QImage::Format_ARGB32);
    image.fill(0);
    for (std::size_t i = 0; i < pixels.size() * 2 && i < std::size_t(COLUMNS * ROWS * SIZE * SIZE); ++i) {
        const int letter = static_cast<int>(i / (SIZE * SIZE)), pixel = static_cast<int>(i % (SIZE * SIZE));
        const int alpha = (i % 2 ? pixels[i / 2] >> 4 : pixels[i / 2] & 0x0f) * 17;
        image.setPixel(letter % COLUMNS * SIZE + pixel % SIZE, letter / COLUMNS * SIZE + pixel / SIZE,
                       qRgba(255, 255, 255, alpha));
    }
    return image;
}

QRgb VideoMemory::colour(std::uint16_t value) {
    const auto scale = [](unsigned component) { return static_cast<int>((component & 0x1f) * 255 / 31); };
    return value == 0 ? qRgba(0, 0, 0, 0) : qRgb(scale(value), scale(value >> 5), scale(value >> 10));
}

QImage VideoMemory::screen(const Bytes& pixels, int width, int height) {
    QImage image(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            image.setPixel(x, y, colour(readU16(pixels, (y * width + x) * 2u)) | 0xff000000u);
        }
    }
    return image;
}
