#pragma once

#include <QImage>

#include "Archive.h"

/**
 * The 1024x512 video memory of the PlayStation.
 *
 * The PC version kept the addresses of the original one: textures, palettes
 * and models only refer to each other through their position in this memory.
 */
class VideoMemory {
public:
    static constexpr int WIDTH = 2048; ///< in bytes
    static constexpr int HEIGHT = 512;

    VideoMemory();

    /// Copies every texture and palette of an archive.
    void upload(const Archive& archive);
    void upload(const Archive::Entry& entry);

    /// Whether a model using this page and palette can be textured.
    bool contains(std::uint16_t page, std::uint16_t palette) const;

    /// The 256x256 texture page described by the header of a model.
    QImage page(std::uint16_t page, std::uint16_t palette) const;

    /// A texture entry coloured with the palette entry that follows it.
    static QImage picture(const Archive::Entry& texture, const Archive::Entry& palette);

    /// Picture stored row by row, one byte per pixel.
    static QImage linear(const Bytes& pixels, int width, int height, const Bytes& palette, std::size_t firstColour = 0);

    /// The 128 letters of the game, 28x28 pixels each, in ASCII order.
    static QImage font(const Bytes& pixels);

    /// Colour of a 16-bit value: 0 is transparent.
    static QRgb colour(std::uint16_t value);

    /// 16-bit picture without palette.
    static QImage screen(const Bytes& pixels, int width = 320, int height = 240);

private:
    Bytes memory;
    std::vector<bool> written;
};
