#include "Stage.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

// The block starts with the addresses of its sections.
constexpr std::size_t SECTIONS = 12;
enum Section { Walls = 2, Zones = 3, Cameras = 9 };

constexpr std::size_t CAMERA_SIZE = 16;
constexpr std::size_t ZONE_SIZE = 44;

template <std::size_t N>
QJsonArray array(const std::array<int, N>& values) {
    QJsonArray result;
    for (int value : values) result.append(value);
    return result;
}

template <typename Points>
QJsonArray points(const Points& list) {
    QJsonArray result;
    for (const Stage::Point& point : list) result.append(array(point));
    return result;
}

class Reader {
public:
    explicit Reader(const Bytes& block) : block(block) {}

    bool has(std::size_t offset, std::size_t size) const {
        return offset <= block.size() && size <= block.size() - offset;
    }

    std::optional<std::size_t> section(Section index) const {
        const std::uint32_t address = readU32(block, index * 4u);
        if (address < Stage::ADDRESS || address - Stage::ADDRESS >= block.size()) return std::nullopt;
        return address - Stage::ADDRESS;
    }

    Stage::Point point(std::size_t offset) const { return {readS16(block, offset), readS16(block, offset + 2)}; }

    std::array<int, 3> position(std::size_t offset) const {
        return {readS16(block, offset), readS16(block, offset + 2), readS16(block, offset + 4)};
    }

    bool readCameras(std::size_t offset, Stage& stage) const {
        if (!has(offset, CAMERA_SIZE)) return false;
        const std::size_t count = readU16(block, offset + 4);
        if (!has(offset, (count + 1) * CAMERA_SIZE)) return false;
        for (std::size_t i = 1; i <= count; ++i) {
            const std::size_t camera = offset + i * CAMERA_SIZE;
            stage.cameras.push_back({position(camera), position(camera + 8), readS16(block, camera + 6)});
        }
        return true;
    }

    bool readWalls(std::size_t offset, Stage& stage) const {
        if (!has(offset, 8)) return false;
        const std::size_t count = block[offset];
        if (!has(offset + 8, count * 4)) return false;
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t wall = offset + readU32(block, offset + 8 + i * 4);
            if (!has(wall, 4)) return false;
            // The number of sides is followed by the levels, one attribute per side, then the points.
            const std::size_t size = block[wall + 1] + 1u;
            if (!has(wall + 4, size * 8)) return false;
            Stage::Wall result{block[wall], readU16(block, wall + 4), {}, {}};
            for (std::size_t j = 1; j < size; ++j) result.solid.push_back(block[wall + 4 + j * 4] & 1);
            for (std::size_t j = 0; j < size; ++j) result.points.push_back(point(wall + 4 + size * 4 + j * 4));
            stage.walls.push_back(std::move(result));
        }
        return true;
    }

    bool readZones(std::size_t offset, Stage& stage) const {
        if (!has(offset, 4)) return false;
        const std::size_t count = readU32(block, offset);
        if (count > block.size() || !has(offset + 4, count * ZONE_SIZE)) return false;
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t zone = offset + 4 + i * ZONE_SIZE;
            Stage::Zone result{block[zone + 4], block[zone + 6], {}, {}};
            for (std::size_t j = 0; j < 4; ++j) {
                result.enter[j] = point(zone + 12 + j * 4);
                result.leave[j] = point(zone + 28 + j * 4);
            }
            stage.zones.push_back(result);
        }
        return true;
    }

private:
    const Bytes& block;
};

} // namespace

std::optional<Stage> Stage::parse(const Bytes& block) {
    if (block.size() < SECTIONS * 4) return std::nullopt;
    const Reader reader(block);
    const auto cameras = reader.section(Cameras), walls = reader.section(Walls), zones = reader.section(Zones);
    Stage stage;
    if (!cameras || !walls || !zones || !reader.readCameras(*cameras, stage) || !reader.readWalls(*walls, stage) ||
        !reader.readZones(*zones, stage)) {
        return std::nullopt;
    }
    return stage;
}

QByteArray Stage::toJson() const {
    QJsonArray cameraList, wallList, zoneList;
    for (const Camera& camera : cameras) {
        cameraList.append(QJsonObject{
            {"position", array(camera.position)}, {"target", array(camera.target)}, {"focal", camera.focal}});
    }
    for (const Wall& wall : walls) {
        QJsonArray solid;
        for (bool side : wall.solid) solid.append(side);
        wallList.append(QJsonObject{
            {"flags", wall.flags}, {"levels", wall.levels}, {"solid", solid}, {"points", points(wall.points)}});
    }
    for (const Zone& zone : zones) {
        zoneList.append(QJsonObject{{"camera", zone.camera}, {"level", zone.level}, {"enter", points(zone.enter)},
                                    {"leave", points(zone.leave)}});
    }
    return QJsonDocument(QJsonObject{{"levelHeight", LEVEL_HEIGHT}, {"cameras", cameraList}, {"walls", wallList},
                                     {"zones", zoneList}}).toJson(QJsonDocument::Compact);
}
