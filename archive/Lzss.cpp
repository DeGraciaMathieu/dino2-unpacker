#include "Lzss.h"

bool Lzss::decompress(const Bytes& packed, Bytes& unpacked) {
    unpacked.clear();
    std::size_t source = 0;
    while (source < packed.size()) {
        unsigned flags = packed[source++];
        for (int bit = 0; bit < 8 && source < packed.size(); ++bit, flags >>= 1) {
            if (flags & 1) {
                unpacked.push_back(packed[source++]);
                continue;
            }
            if (source + 1 >= packed.size()) return false;
            const unsigned low = packed[source++];
            const unsigned high = packed[source++];
            const std::size_t distance = low | ((high & 0x0f) << 8);
            const std::size_t length = (high >> 4) + 2;
            if (distance == 0 || distance > unpacked.size()) return false;
            for (std::size_t i = 0; i < length; ++i) {
                unpacked.push_back(unpacked[unpacked.size() - distance]);
            }
        }
    }
    return true;
}
