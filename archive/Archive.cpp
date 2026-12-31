#include "Archive.h"

#include <cstring>
#include <fstream>
#include <iterator>

#include "Lzss.h"

namespace {

constexpr std::size_t SECTOR = 0x800;
constexpr std::size_t ENTRY = 0x20;
constexpr char END_OF_DIRECTORY[] = "dummy header    ";

bool isPacked(std::uint32_t type) {
    return type == Archive::PackedData || type == Archive::PackedTexture || type == Archive::PackedOverlay;
}

} // namespace

bool Archive::isArchive(const Bytes& file, std::size_t offset) {
    if (offset > file.size() || file.size() - offset < SECTOR) return false;
    for (std::size_t entry = 0; entry < SECTOR; entry += ENTRY) {
        if (std::memcmp(&file[offset + entry], END_OF_DIRECTORY, 16) == 0) return entry > 0;
    }
    return false;
}

std::optional<Archive> Archive::parse(const Bytes& file, std::size_t offset) {
    if (!isArchive(file, offset)) return std::nullopt;

    Archive archive;
    std::size_t payload = offset + SECTOR;
    for (std::size_t header = offset; std::memcmp(&file[header], END_OF_DIRECTORY, 16) != 0; header += ENTRY) {
        const std::size_t size = readU32(file, header + 4);
        if (payload > file.size() || size > file.size() - payload) return std::nullopt;

        Entry entry{readU32(file, header), readU32(file, header + 8), readU16(file, header + 12),
                    readU16(file, header + 14), {}};
        const Bytes stored(file.begin() + payload, file.begin() + payload + size);
        if (!isPacked(entry.type)) {
            entry.data = stored;
        } else if (!Lzss::decompress(stored, entry.data)) {
            return std::nullopt;
        }
        archive.entries.push_back(std::move(entry));
        payload += (size + SECTOR - 1) / SECTOR * SECTOR;
    }
    archive.end = payload;
    return archive;
}

Bytes Archive::readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}
