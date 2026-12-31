#pragma once

#include "unpacker.h"
#include "../archive/Archive.h"
#include "../model/Model.h"

/// Extracts everything known from an archive, see archive/Archive.h
class ArchiveUnpacker : public Unpacker {
public:
    ArchiveUnpacker(std::string filename);

    int unpack() override;
    std::string getName() override;

private:
    bool saveModels(const Archive& archive);
    bool saveVictims(const Model& creature, const std::string& base);
};
