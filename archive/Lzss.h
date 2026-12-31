#pragma once

#include "Bytes.h"

namespace Lzss {

/// Unpacks a whole block. Returns false if the stream is damaged.
bool decompress(const Bytes& packed, Bytes& unpacked);

} // namespace Lzss
