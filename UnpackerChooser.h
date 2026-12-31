#pragma once

#include <filesystem>

#include "archive/Archive.h"
#include "unpacker/ArchiveUnpacker.h"
#include "unpacker/ItemUnpacker.h"
#include "unpacker/DechunkerUnpacker.h"
#include "unpacker/PXLUnpacker.h"
#include "unpacker/StageDBSUnpacker.h"
#include "unpacker/FileUnpacker.h"
#include "unpacker/MapUnpacker.h"

class UnpackerChooser {
    public:
        static Unpacker *getUnpackerByFilename(std::string filename) {
            std::string base = std::filesystem::path(filename).filename().string();
            if (base == "ITEM.DAT") {
                return new ItemUnpacker(filename);
            } else if (base == "FILE.DAT") {
                return new FileUnpacker(filename);
            } else if (base == "MAP.DAT") {
                return new MapUnpacker(filename);
            } else if (base.find(".PXL") != std::string::npos) {
                return new PXLUnpacker(filename);
            } else if (base.find(".DBS") != std::string::npos) {
                return new StageDBSUnpacker(filename);
            } else if (Archive::isArchive(Archive::readFile(filename))) {
                return new ArchiveUnpacker(filename);
            }
            return new DechunkerUnpacker(filename);
        }
};
