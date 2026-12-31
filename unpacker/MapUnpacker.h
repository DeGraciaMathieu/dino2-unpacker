#pragma once

#include <array>

#include "unpacker.h"
#include "../archive/Bytes.h"

/// Maps of the stages, from MAP.DAT: 16-colour pictures of 256x256 pixels.
class MapUnpacker : public Unpacker {
public:
    MapUnpacker(std::string filename);

    int unpack() override;
    std::string getName() override;

    /// Two pictures for each stage, the second one for its upper level. They
    /// are the same when the stage has only one.
    static std::vector<std::array<QImage, 2>> read(const Bytes& file);
};
