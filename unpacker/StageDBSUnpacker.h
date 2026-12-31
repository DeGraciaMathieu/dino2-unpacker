#pragma once

#include "unpacker.h"
#include "../archive/Archive.h"

/**
 * Backgrounds of a stage, one per camera.
 *
 * Each one is an archive holding the picture, and the pieces of scenery that
 * are drawn again over the characters when they walk behind them.
 */
class StageDBSUnpacker : public Unpacker {
public:
    static constexpr int WIDTH = 320;
    static constexpr int HEIGHT = 240;

    struct Background {
        Bytes jpeg;
        /// Pieces of scenery in front of the characters, transparent elsewhere.
        QImage overlay;
        /// Distance of each piece from the camera, 0 where there is none.
        QImage depth;
        /// Parts of the scenery kept as ordinary pictures, in a few stages: the
        /// ship, which moves over the sea, and things very close to the camera.
        QImage sprites;
    };

    StageDBSUnpacker(std::string filename);

    int unpack() override;
    std::string getName() override;

    static std::vector<Background> read(const Bytes& file);
};
