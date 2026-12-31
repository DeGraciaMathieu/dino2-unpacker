#pragma once

#include <QByteArray>

#include <array>
#include <optional>
#include <vector>

#include "../archive/Bytes.h"
#include "Script.h"

/// Cameras and walls of a stage, from the ST*.DAT files. y points down.
struct Stage {
    static constexpr std::uint32_t ADDRESS = 0x5e0000;
    /// Height of one level: the ground is at y = -level * LEVEL_HEIGHT.
    static constexpr int LEVEL_HEIGHT = 1000;

    using Point = std::array<int, 2>; ///< x and z

    struct Camera {
        std::array<int, 3> position, target;
        int focal; ///< distance of the screen, for a width of 320
        bool shown = false; ///< by a zone or by a script
    };

    /// Walls stop who comes from their inner side. Areas, with the flag 0x40,
    /// cannot be left, and obstacles turn the other way round.
    struct Wall {
        int flags;
        int levels;                ///< one bit for each level where the wall exists
        std::vector<bool> solid;   ///< one per side
        std::vector<Point> points; ///< closed line: the last point is the first one
    };

    /// The game shows a camera when the player enters the first area, and
    /// keeps it until the player leaves the second one.
    struct Zone {
        int camera, level;
        std::array<Point, 4> enter, leave;
    };

    std::vector<Camera> cameras;
    std::vector<Wall> walls;
    std::vector<Zone> zones;
    std::optional<Script> script;

    static std::optional<Stage> parse(const Bytes& block);
    QByteArray toJson() const;
};
