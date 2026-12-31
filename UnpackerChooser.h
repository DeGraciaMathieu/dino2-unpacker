#pragma once

#include <filesystem>

#include "archive/Archive.h"
#include "unpacker/ArchiveUnpacker.h"
#include "unpacker/ItemUnpacker.h"
#include "unpacker/DoorUnpacker.h"
#include "unpacker/DechunkerUnpacker.h"
#include "unpacker/PXLUnpacker.h"
#include "unpacker/StageDBSUnpacker.h"
#include "unpacker/FileUnpacker.h"
#include "unpacker/WEPUnpacker.h"
#include "unpacker/ModelUnpacker.h"

class UnpackerChooser {
    public:
        static bool isEnemyModelFile(const std::string& filename) {
            constexpr std::size_t ENEMY_FILE_NAME_LENGTH = 7; // E00.DAT
            constexpr std::size_t EXTENSION_OFFSET = 3;
            constexpr const char* DAT_EXTENSION = ".DAT";

            return filename.size() == ENEMY_FILE_NAME_LENGTH &&
                   filename.front() == 'E' &&
                   filename.substr(EXTENSION_OFFSET) == DAT_EXTENSION;
        }

        static Unpacker *getUnpackerByFilename(std::string filename) {
            std::string base = std::filesystem::path(filename).filename().string();
            if (base == "ITEM.DAT") {
                return new ItemUnpacker(filename);
            } else if (base == "FILE.DAT") {
                return new FileUnpacker(filename);
            } else if (base.find("DOOR") != std::string::npos) {
                return new DoorUnpacker(filename);
            } else if (base.find(".PXL") != std::string::npos) {
                return new PXLUnpacker(filename);
            } else if (base.find(".DBS") != std::string::npos) {
                return new StageDBSUnpacker(filename);
            } else if (base.find("WEP_") != std::string::npos) {
                return new WEPUnpacker(filename);
            } else if (base == "RESULT.DAT" || isEnemyModelFile(base)) {
                return new ModelUnpacker(filename);
            } else if (Archive::isArchive(Archive::readFile(filename))) {
                return new ArchiveUnpacker(filename);
            }
            return new DechunkerUnpacker(filename);
        }
};
