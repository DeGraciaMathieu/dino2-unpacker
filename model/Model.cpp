#include "Model.h"

#include <algorithm>

namespace {

constexpr std::size_t HEADER = 0x1c;
constexpr std::size_t BONE = 0x14;
constexpr std::size_t VERTEX = 8;
constexpr std::size_t TRIANGLE = 12;
constexpr std::size_t QUAD = 16;
constexpr std::size_t ANIMATION_HEADER = 0x10;
constexpr std::size_t MAX_BONES = 64;
constexpr std::size_t MAX_POSES = 2000;
constexpr std::size_t MAX_ANIMATED_BONES = 32;
constexpr std::uint16_t MAX_DURATION = 600;
constexpr std::uint8_t ROOT = 0xff;

struct Header {
    std::size_t vertices, normals, triangles, quads;
    std::size_t triangleCount, quadCount, boneCount;
    std::size_t end;
};

Model::Vector readVector(const Bytes& block, std::size_t offset) {
    return {readS16(block, offset), readS16(block, offset + 2), readS16(block, offset + 4)};
}

/// The addresses of a header are redundant enough to recognise one anywhere.
bool readHeader(const Bytes& block, std::uint32_t address, std::size_t offset, Header& header) {
    if (offset + HEADER > block.size()) return false;
    std::size_t* const fields[] = {&header.vertices, &header.normals, &header.triangles, &header.quads};
    for (int i = 0; i < 4; ++i) {
        const std::uint32_t pointer = readU32(block, offset + i * 4u);
        if (pointer < address || pointer - address > block.size()) return false;
        *fields[i] = pointer - address;
    }
    header.triangleCount = readU16(block, offset + 16);
    header.quadCount = readU16(block, offset + 18);
    header.boneCount = readU32(block, offset + 20);
    if (header.boneCount == 0 || header.boneCount > MAX_BONES) return false;
    header.end = header.quads + header.quadCount * QUAD;

    return header.triangleCount + header.quadCount > 0 &&
           header.vertices == offset + HEADER + header.boneCount * BONE &&
           header.normals > header.vertices && (header.normals - header.vertices) % VERTEX == 0 &&
           header.triangles - header.normals == header.normals - header.vertices &&
           header.quads == header.triangles + header.triangleCount * TRIANGLE && header.end <= block.size();
}

bool readMesh(const Bytes& block, const Header& header, Model& model) {
    const std::size_t count = (header.normals - header.vertices) / VERTEX;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t vertex = header.vertices + i * VERTEX;
        // Unused vertices are filled with the text "Ryuta...": attach them to the root.
        const std::uint16_t bone = readU16(block, vertex + 6);
        model.vertices.push_back({readVector(block, vertex), readVector(block, header.normals + i * VERTEX),
                                  bone < header.boneCount ? bone : 0});
    }

    const auto corner = [&](std::size_t face, std::size_t corners, std::size_t index, std::size_t uv) {
        const std::size_t texture = face + corners * 2 + uv * 2;
        return Model::Corner{readU16(block, face + index * 2), block[texture], block[texture + 1]};
    };
    for (std::size_t i = 0; i < header.triangleCount; ++i) {
        // The texture coordinates of a triangle are shifted by one corner.
        const std::size_t face = header.triangles + i * TRIANGLE;
        model.triangles.push_back({corner(face, 3, 0, 1), corner(face, 3, 1, 2), corner(face, 3, 2, 0)});
    }
    for (std::size_t i = 0; i < header.quadCount; ++i) {
        const std::size_t face = header.quads + i * QUAD;
        const auto at = [&](std::size_t index) { return corner(face, 4, index, index); };
        model.triangles.push_back({at(0), at(1), at(2)});
        model.triangles.push_back({at(1), at(3), at(2)});
    }
    return std::all_of(model.triangles.begin(), model.triangles.end(), [&](const auto& triangle) {
        return std::all_of(triangle.begin(), triangle.end(), [&](const auto& c) { return c.vertex < count; });
    });
}

/// A pose has a header, one rotation per bone, and is aligned on 4 bytes.
/// The angles are stored in the order z, y, x.
std::size_t poseSize(std::size_t bones) {
    return (16 + bones * 6 + 3) / 4 * 4;
}

/// Each pose has its date and its duration: they only add up when the offset
/// and the number of bones are right.
bool isAnimation(const Bytes& block, std::size_t poses, std::size_t count, std::size_t bones) {
    const std::size_t size = poseSize(bones);
    if (poses > block.size() || count * size > block.size() - poses) return false;
    std::uint16_t date = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint16_t duration = readU16(block, poses + i * size + 6);
        if (readU16(block, poses + i * size + 4) != date || duration == 0 || duration > MAX_DURATION) return false;
        date += duration;
    }
    return true;
}

Model::Animation readPoses(const Bytes& block, std::size_t poses, std::size_t count, std::size_t bones) {
    Model::Animation animation;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t pose = poses + i * poseSize(bones);
        Model::Pose current{readU16(block, pose + 6), readVector(block, pose + 8), 0, {}};
        for (std::size_t bone = 0; bone < bones; ++bone) {
            const Model::Vector stored = readVector(block, pose + 16 + bone * 6);
            current.rotations.push_back({stored[2], stored[1], stored[0]});
        }
        // Where other bones have an angle around y, the root has the distance
        // covered: it is the opposite of the slide of the foot on the ground.
        current.advance = current.rotations[0][1];
        current.rotations[0][1] = 0;
        animation.push_back(std::move(current));
    }
    return animation;
}

} // namespace

std::vector<Model> Model::findAll(const Bytes& block, std::uint32_t address) {
    const std::vector<Animation> animations = findAnimations(block);
    std::vector<Model> models;
    std::size_t offset = 0;
    while (offset + HEADER <= block.size()) {
        Header header{};
        Model model;
        if (!readHeader(block, address, offset, header) || !readMesh(block, header, model)) {
            offset += 4;
            continue;
        }
        model.texturePage = readU16(block, offset + 24);
        model.palette = readU16(block, offset + 26);
        for (std::size_t i = 0; i < header.boneCount; ++i) {
            const std::size_t bone = offset + HEADER + i * BONE;
            const std::uint8_t parent = block[bone + 6];
            model.bones.push_back({readVector(block, bone),
                                   parent == ROOT || parent >= i ? Bone::NO_PARENT : static_cast<int>(parent)});
        }
        for (const Animation& animation : animations) {
            if (animation[0].rotations.size() == header.boneCount) model.animations.push_back(animation);
        }
        models.push_back(std::move(model));
        offset = header.end;
    }
    return models;
}

std::vector<Model::Animation> Model::findAnimations(const Bytes& block) {
    std::vector<Animation> animations;
    std::size_t offset = 0;
    while (offset + ANIMATION_HEADER <= block.size()) {
        const std::size_t count = readU32(block, offset);
        const std::size_t poses = offset + ANIMATION_HEADER;
        std::size_t bones = MAX_ANIMATED_BONES + 1;
        // Two poses are too few to be sure that it is not a coincidence.
        if (count > 2 && count <= MAX_POSES) {
            for (bones = 2; bones <= MAX_ANIMATED_BONES && !isAnimation(block, poses, count, bones);) ++bones;
        }
        if (bones > MAX_ANIMATED_BONES) {
            offset += 4;
            continue;
        }
        animations.push_back(readPoses(block, poses, count, bones));
        offset = poses + count * poseSize(bones);
    }
    return animations;
}
