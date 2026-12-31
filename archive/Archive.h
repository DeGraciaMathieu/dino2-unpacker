#pragma once

#include <optional>
#include <string>
#include <vector>

#include "Bytes.h"

/**
 * The container used by nearly every file of the game.
 *
 * It starts with a 0x800-byte directory of 0x20-byte entries, closed by the
 * text "dummy header". The payloads follow, each one aligned on 0x800 bytes.
 */
class Archive {
public:
    enum Type : std::uint32_t {
        Data = 0,
        Texture = 1,
        Palette = 2,
        SoundBank = 3,
        Music = 4,
        PackedData = 5,
        PackedTexture = 6,
        Font = 7,
        PackedOverlay = 8,
    };

    struct Entry {
        std::uint32_t type;
        /// Where the console loads the data. For a texture or a palette, the
        /// position in video memory: x in the low half, y in the high half.
        std::uint32_t address;
        /// Size in video memory, x being counted in 16-bit units.
        std::uint16_t width;
        std::uint16_t height;
        /// Content, already unpacked.
        Bytes data;

        bool isTexture() const { return type == Texture || type == PackedTexture; }
        bool isPalette() const { return type == Palette; }
        /// A 320x240 picture in 16-bit colours, stored as ordinary data.
        bool isScreen() const { return type == PackedData && data.size() == 320 * 240 * 2; }
        /// A 256x256 picture followed by its palette: the armours.
        bool isPicture() const { return type == PackedData && data.size() == 256 * 256 + 512; }
    };

    static bool isArchive(const Bytes& file, std::size_t offset = 0);

    /// Reads the archive found at the given offset, or nothing if it is damaged.
    static std::optional<Archive> parse(const Bytes& file, std::size_t offset = 0);

    static Bytes readFile(const std::string& path);

    std::vector<Entry> entries;
    /// Offset of what follows the archive in the file.
    std::size_t end = 0;
};
