#pragma once

#include "unpacker.h"

/// Extracts everything known from an archive, see archive/Archive.h
class ArchiveUnpacker : public Unpacker {
public:
    ArchiveUnpacker(std::string filename);

    int unpack() override;
    std::string getName() override;
};
