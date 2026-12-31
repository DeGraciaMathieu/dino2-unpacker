#include "GltfWriter.h"

#include <QBuffer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace {

constexpr double SCALE = 0.001;
constexpr double TICKS_PER_SECOND = 60.0;
constexpr double PI = 3.14159265358979323846;

enum ComponentType { UnsignedByte = 5121, UnsignedShort = 5123, Float = 5126 };

/// Appends typed data to the binary chunk and describes it in the JSON one.
class Buffer {
public:
    int accessor(const std::vector<float>& values, int components, bool bounds = false) {
        static const char* const names[] = {"", "SCALAR", "VEC2", "VEC3", "VEC4"};
        QJsonObject accessor = describe(values, Float, components == 16 ? "MAT4" : names[components],
                                        values.size() / components);
        if (bounds) {
            QJsonArray low, high;
            for (int i = 0; i < components; ++i) {
                float smallest = values[i], greatest = values[i];
                for (std::size_t j = i; j < values.size(); j += components) {
                    smallest = std::min(smallest, values[j]);
                    greatest = std::max(greatest, values[j]);
                }
                low.append(smallest);
                high.append(greatest);
            }
            accessor["min"] = low;
            accessor["max"] = high;
        }
        return add(accessor);
    }

    int joints(const std::vector<std::uint8_t>& values) {
        return add(describe(values, UnsignedByte, "VEC4", values.size() / 4));
    }

    int view(const char* data, std::size_t size) {
        while (bytes.size() % 4) bytes.append('\0');
        views.append(QJsonObject{{"buffer", 0}, {"byteOffset", bytes.size()}, {"byteLength", qint64(size)}});
        bytes.append(data, static_cast<int>(size));
        return static_cast<int>(views.size()) - 1;
    }

    QByteArray bytes;
    QJsonArray views, accessors;

private:
    template <typename T>
    QJsonObject describe(const std::vector<T>& values, ComponentType type, const char* shape, std::size_t count) {
        return {{"bufferView", view(reinterpret_cast<const char*>(values.data()), values.size() * sizeof(T))},
                {"componentType", type}, {"count", qint64(count)}, {"type", shape}};
    }

    int add(const QJsonObject& accessor) {
        accessors.append(accessor);
        return static_cast<int>(accessors.size()) - 1;
    }
};

QJsonArray array(const Model::Vector& vector) {
    return {vector[0], vector[1], vector[2]};
}

std::array<double, 4> multiply(const std::array<double, 4>& a, const std::array<double, 4>& b) {
    return {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
            a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
}

QJsonObject animation(const Model::Animation& poses, std::size_t bones, int index, Buffer& buffer) {
    std::vector<float> times, roots;
    double time = 0;
    for (const Model::Pose& pose : poses) {
        times.push_back(static_cast<float>(time));
        time += std::max<int>(pose.duration, 1) / TICKS_PER_SECOND;
        roots.insert(roots.end(), {float(pose.root[0]), float(pose.root[1]), float(pose.root[2] + pose.advance)});
    }
    const int input = buffer.accessor(times, 1, true);

    QJsonArray channels, samplers;
    const auto add = [&](int node, const char* property, int output) {
        channels.append(QJsonObject{{"sampler", samplers.size()}, {"target", QJsonObject{{"node", node}, {"path", property}}}});
        samplers.append(QJsonObject{{"input", input}, {"output", output}, {"interpolation", "LINEAR"}});
    };
    add(0, "translation", buffer.accessor(roots, 3));
    for (std::size_t bone = 0; bone < bones; ++bone) {
        std::vector<float> rotations;
        std::array<double, 4> previous{};
        for (const Model::Pose& pose : poses) {
            std::array<double, 4> current = GltfWriter::quaternion(pose.rotations[bone]);
            // q and -q are the same rotation: keep the one closest to the previous pose.
            double dot = 0;
            for (int i = 0; i < 4; ++i) dot += current[i] * previous[i];
            for (double& value : current) {
                if (dot < 0) value = -value;
                rotations.push_back(static_cast<float>(value));
            }
            previous = current;
        }
        add(static_cast<int>(bone), "rotation", buffer.accessor(rotations, 4));
    }
    return {{"name", QString("animation_%1").arg(index, 3, 10, QChar('0'))}, {"channels", channels}, {"samplers", samplers}};
}

} // namespace

std::array<double, 4> GltfWriter::quaternion(const Model::Vector& rotation) {
    // The game multiplies its matrices in the order Y, X, Z (function 0x4c0ff0 of the PC version).
    std::array<double, 4> axes[3]{};
    for (int axis = 0; axis < 3; ++axis) {
        const double half = rotation[axis] * PI / 4096.0;
        axes[axis][axis] = std::sin(half);
        axes[axis][3] = std::cos(half);
    }
    return multiply(multiply(axes[1], axes[0]), axes[2]);
}

bool GltfWriter::write(const Model& model, const QImage& texture, const std::string& path) {
    Buffer buffer;

    // Bones come first in the list of nodes, so that both share their index.
    const std::size_t boneCount = model.bones.size();
    std::vector<std::array<int, 3>> origins;
    std::vector<QJsonArray> children(boneCount);
    QJsonArray roots, joints;
    std::vector<float> inverses;
    for (std::size_t i = 0; i < boneCount; ++i) {
        const Model::Bone& bone = model.bones[i];
        std::array<int, 3> origin{bone.offset[0], bone.offset[1], bone.offset[2]};
        if (bone.parent == Model::Bone::NO_PARENT) {
            roots.append(int(i));
        } else {
            for (int axis = 0; axis < 3; ++axis) origin[axis] += origins[bone.parent][axis];
            children[bone.parent].append(int(i));
        }
        origins.push_back(origin);
        joints.append(int(i));
        const float inverse[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0,
                                   float(-origin[0]), float(-origin[1]), float(-origin[2]), 1};
        inverses.insert(inverses.end(), inverse, inverse + 16);
    }
    QJsonArray nodes;
    for (std::size_t i = 0; i < boneCount; ++i) {
        QJsonObject node{{"name", QString("bone_%1").arg(i)}, {"translation", array(model.bones[i].offset)}};
        if (!children[i].isEmpty()) node["children"] = children[i];
        nodes.append(node);
    }

    std::vector<float> positions, normals, coordinates, weights;
    std::vector<std::uint8_t> bones;
    for (const auto& triangle : model.triangles) {
        for (const Model::Corner& corner : triangle) {
            const Model::Vertex& vertex = model.vertices[corner.vertex];
            for (int axis = 0; axis < 3; ++axis) {
                positions.push_back(static_cast<float>(vertex.position[axis] + origins[vertex.bone][axis]));
            }
            // Normals point inwards in the game.
            const double x = -vertex.normal[0], y = -vertex.normal[1], z = -vertex.normal[2];
            const double length = std::sqrt(x * x + y * y + z * z);
            normals.push_back(length > 0 ? float(x / length) : 0);
            normals.push_back(length > 0 ? float(y / length) : -1);
            normals.push_back(length > 0 ? float(z / length) : 0);
            coordinates.push_back((corner.u + 0.5f) / 256);
            coordinates.push_back((corner.v + 0.5f) / 256);
            bones.insert(bones.end(), {static_cast<std::uint8_t>(vertex.bone), 0, 0, 0});
            weights.insert(weights.end(), {1, 0, 0, 0});
        }
    }

    const QJsonObject attributes{{"POSITION", buffer.accessor(positions, 3, true)},
                                 {"NORMAL", buffer.accessor(normals, 3)},
                                 {"TEXCOORD_0", buffer.accessor(coordinates, 2)},
                                 {"JOINTS_0", buffer.joints(bones)},
                                 {"WEIGHTS_0", buffer.accessor(weights, 4)}};
    const int inverseMatrices = buffer.accessor(inverses, 16);

    // The game has y pointing down: half a turn around x puts models upright.
    const int meshNode = int(boneCount), sceneNode = int(boneCount) + 1;
    nodes.append(QJsonObject{{"name", "mesh"}, {"mesh", 0}, {"skin", 0}});
    nodes.append(QJsonObject{{"name", "skeleton"}, {"children", roots}, {"rotation", QJsonArray{1, 0, 0, 0}},
                             {"scale", QJsonArray{SCALE, SCALE, SCALE}}});

    QJsonObject surface{{"metallicFactor", 0}, {"roughnessFactor", 1}};
    QJsonObject root{{"asset", QJsonObject{{"version", "2.0"}, {"generator", "dino2-unpacker"}}},
                     {"scene", 0},
                     {"scenes", QJsonArray{QJsonObject{{"nodes", QJsonArray{meshNode, sceneNode}}}}}};
    if (!texture.isNull()) {
        QBuffer png;
        png.open(QIODevice::WriteOnly);
        if (!texture.save(&png, "PNG")) return false;
        const int view = buffer.view(png.data().constData(), png.data().size());
        root["images"] = QJsonArray{QJsonObject{{"bufferView", view}, {"mimeType", "image/png"}}};
        root["samplers"] = QJsonArray{QJsonObject{{"magFilter", 9728}, {"minFilter", 9728}}};
        root["textures"] = QJsonArray{QJsonObject{{"source", 0}, {"sampler", 0}}};
        surface["baseColorTexture"] = QJsonObject{{"index", 0}};
    }
    root["materials"] = QJsonArray{QJsonObject{{"pbrMetallicRoughness", surface}, {"alphaMode", "MASK"}, {"doubleSided", true}}};
    root["meshes"] = QJsonArray{QJsonObject{{"primitives", QJsonArray{QJsonObject{{"attributes", attributes}, {"material", 0}}}}}};
    root["skins"] = QJsonArray{QJsonObject{{"joints", joints}, {"inverseBindMatrices", inverseMatrices}}};

    QJsonArray animations;
    for (const Model::Animation& poses : model.animations) {
        animations.append(animation(poses, boneCount, int(animations.size()), buffer));
    }
    if (!animations.isEmpty()) root["animations"] = animations;

    while (buffer.bytes.size() % 4) buffer.bytes.append('\0');
    root["nodes"] = nodes;
    root["accessors"] = buffer.accessors;
    root["bufferViews"] = buffer.views;
    root["buffers"] = QJsonArray{QJsonObject{{"byteLength", buffer.bytes.size()}}};
    QByteArray json = QJsonDocument(root).toJson(QJsonDocument::Compact);
    while (json.size() % 4) json.append(' ');

    std::ofstream file(path, std::ios::binary);
    const auto number = [&](std::uint32_t value) {
        const char data[] = {char(value), char(value >> 8), char(value >> 16), char(value >> 24)};
        file.write(data, 4);
    };
    file.write("glTF", 4);
    number(2);
    number(static_cast<std::uint32_t>(12 + 8 + json.size() + 8 + buffer.bytes.size()));
    number(static_cast<std::uint32_t>(json.size()));
    file.write("JSON", 4);
    file.write(json.constData(), json.size());
    number(static_cast<std::uint32_t>(buffer.bytes.size()));
    file.write("BIN\0", 4);
    file.write(buffer.bytes.constData(), buffer.bytes.size());
    return static_cast<bool>(file);
}
