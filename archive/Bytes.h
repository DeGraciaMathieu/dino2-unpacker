#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

using Bytes = std::vector<std::uint8_t>;

/// Little-endian reads. The caller checks the bounds.
inline std::uint16_t readU16(const Bytes& data, std::size_t offset) {
    return static_cast<std::uint16_t>(data[offset] | (data[offset + 1] << 8));
}

inline std::int16_t readS16(const Bytes& data, std::size_t offset) {
    return static_cast<std::int16_t>(readU16(data, offset));
}

inline std::uint32_t readU32(const Bytes& data, std::size_t offset) {
    return readU16(data, offset) | (static_cast<std::uint32_t>(readU16(data, offset + 2)) << 16);
}
