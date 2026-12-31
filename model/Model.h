#pragma once

#include <array>
#include <vector>

#include "../archive/Bytes.h"

/**
 * A 3D model: a skeleton, and a mesh whose vertices each follow one bone.
 *
 * Units are those of the game, with y pointing down. Angles go from 0 to 4096.
 */
struct Model {
    using Vector = std::array<std::int16_t, 3>;

    struct Bone {
        static constexpr int NO_PARENT = -1;
        Vector offset; ///< from the parent
        int parent;
    };

    struct Vertex {
        Vector position; ///< from the bone
        Vector normal;
        int bone;
    };

    struct Corner {
        std::uint16_t vertex;
        std::uint8_t u, v;
    };

    struct Pose {
        std::uint16_t duration;
        Vector root;
        int advance; ///< distance covered straight ahead since the start
        std::vector<Vector> rotations; ///< one per bone, applied in the order Z, X, Y
    };
    using Animation = std::vector<Pose>;

    std::vector<Bone> bones;
    std::vector<Vertex> vertices;
    std::vector<std::array<Corner, 3>> triangles;
    std::vector<Animation> animations;

    /// Position of the texture in video memory, see VideoMemory::page
    std::uint16_t texturePage = 0;
    std::uint16_t palette = 0;

    /// Finds every model of a block loaded at the given address.
    static std::vector<Model> findAll(const Bytes& block, std::uint32_t address);

    /// Finds every animation of a block, whatever its skeleton: the number of
    /// bones is the one of its poses. Creatures come with the animations of the
    /// character they catch, and cutscenes have nothing but animations.
    static std::vector<Animation> findAnimations(const Bytes& block);
};
