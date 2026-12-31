#include <QtTest>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cmath>

#include "Fixtures.h"
#include "model/GltfWriter.h"
#include "unpacker/ArchiveUnpacker.h"

using namespace Fixtures;

class ModelsTest : public QObject {
    Q_OBJECT

    static Bytes bytes(const QByteArray& data) { return Bytes(data.begin(), data.end()); }

    /// Walks 130 units per pose, and gives other angles to each bone.
    static QByteArray animation(int bones, int poses) {
        QByteArray data;
        appendU32(data, poses);
        data.append(16, '\0');
        for (int pose = 0; pose < poses; ++pose) {
            QByteArray current;
            for (int value : {30 * pose, 30, 0, -900, pose, 0, 0, 130 * pose}) appendU16(current, static_cast<quint16>(value));
            for (int bone = 0; bone < bones; ++bone) {
                for (int axis = 1; axis <= 3; ++axis) appendU16(current, static_cast<quint16>(pose * (100 * bone + axis)));
            }
            while (current.size() % 4) current.append('\0');
            data += current;
        }
        return data;
    }

    /// A triangle held by the second of two bones, animated, with an animation for another skeleton.
    static QByteArray animatedModel() {
        const quint32 vertices = MESH_ADDRESS + 0x1c + 2 * 20;
        const quint32 normals = vertices + 3 * 8, triangles = normals + 3 * 8, quads = triangles + 12;
        QByteArray data;
        for (quint32 pointer : {vertices, normals, triangles, quads}) appendU32(data, pointer);
        appendU16(data, 1);
        appendU16(data, 0);
        appendU32(data, 2);
        appendU32(data, 0);
        data += bone(0, -1000, 0, 0xff) + bone(50, 0, 0, 0);
        for (int x : {0, 10, 20}) for (int value : {x, 0, 0, 1}) appendU16(data, value);
        for (int i = 0; i < 3; ++i) for (int value : {0, 0, 4096, 0}) appendU16(data, value);
        for (int value : {0, 1, 2, 0, 0, 0}) appendU16(data, value);
        const QByteArray own = animation(2, 3);
        appendU32(data, quads + 8);
        appendU32(data, quads + 8 + own.size());
        data += own + animation(3, 4);
        return data;
    }

private slots:
    void readsMesh() {
        const auto models = Model::findAll(bytes(mesh()), MESH_ADDRESS);
        QCOMPARE(models.size(), std::size_t(1));
        const Model& model = models[0];

        QCOMPARE(model.texturePage, std::uint16_t(0x9e));
        QCOMPARE(model.palette, std::uint16_t(0x7fc0));
        QCOMPARE(model.triangles.size(), std::size_t(3)); // one triangle, and a quad cut in two
        QCOMPARE(int(model.vertices[3].position[1]), -500);
        QCOMPARE(int(model.triangles[0][0].u), 64); // shifted by one corner
        QCOMPARE(int(model.triangles[2][1].vertex), 3);
        QVERIFY(model.animations.empty());
    }

    void findsModelsAnywhereInABlock() {
        const QByteArray padding(20, 'x');
        QVERIFY(Model::findAll(bytes(padding), MESH_ADDRESS).empty());
        QVERIFY(Model::findAll(bytes(mesh()), MESH_ADDRESS + 4).empty()); // wrong address
        QCOMPARE(Model::findAll(bytes(padding + mesh()), MESH_ADDRESS - 20).size(), std::size_t(1));
    }

    void ignoresTruncatedModels() {
        const QByteArray model = animatedModel();
        for (int size = 0; size < model.size(); size += 7) Model::findAll(bytes(model.left(size)), MESH_ADDRESS);
    }

    void readsSkeletonAndAnimations() {
        const auto models = Model::findAll(bytes(animatedModel()), MESH_ADDRESS);
        QCOMPARE(models.size(), std::size_t(1));
        const Model& model = models[0];

        QCOMPARE(model.bones[0].parent, int(Model::Bone::NO_PARENT));
        QCOMPARE(model.bones[1].parent, 0);
        QCOMPARE(int(model.bones[1].offset[0]), 50);
        QCOMPARE(model.animations.size(), std::size_t(1));
        const Model::Pose& pose = model.animations[0].at(1);
        QCOMPARE(int(pose.duration), 30);
        QCOMPARE(int(pose.root[1]), -900);
        QCOMPARE(pose.advance, 130);
        QCOMPARE(pose.rotations[0], (Model::Vector{1, 2, 3}));
        QCOMPARE(pose.rotations[1], (Model::Vector{101, 102, 103}));

        const auto all = Model::findAnimations(bytes(animatedModel()));
        QCOMPARE(all.size(), std::size_t(2));
        QCOMPARE(all[1].size(), std::size_t(4));
        QCOMPARE(all[1][0].rotations.size(), std::size_t(3));
    }

    /// The expected matrix was computed by the code of the game itself.
    void rotatesLikeTheGame() {
        const double expected[3][3] = {{1360, -2126, 3225}, {3644, -427, -1819}, {1279, 3474, 1749}};
        const auto [x, y, z, w] = GltfWriter::quaternion({300, 700, 1100});
        const double matrix[3][3] = {
            {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
            {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
            {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)},
        };
        for (int row = 0; row < 3; ++row) {
            for (int column = 0; column < 3; ++column) {
                QVERIFY(std::abs(matrix[row][column] * 4096 - expected[row][column]) < 2);
            }
        }
    }

    void writesATexturedGlb() {
        QTemporaryDir dir;
        const QString path = dir.filePath("ANY.DAT");
        QVERIFY(write(path, archive({
            {1, numberedTiles(), 0x01000380, size(64, 256)},
            {2, redPalette(), 0x01ff0000, size(256, 1)},
            {5, packLiterals(mesh()), MESH_ADDRESS},
        })));
        QCOMPARE(ArchiveUnpacker(path.toStdString()).unpack(), 0);

        const QByteArray glb = read(path + ".model.0.glb");
        QVERIFY(glb.startsWith("glTF"));
        const auto number = [&](int offset) { return qFromLittleEndian<quint32>(glb.constData() + offset); };
        QCOMPARE(number(8), quint32(glb.size()));
        const QJsonObject json = QJsonDocument::fromJson(glb.mid(20, int(number(12)))).object();
        QCOMPARE(json["images"].toArray().size(), 1);
        QCOMPARE(json["skins"].toArray().size(), 1);
        QCOMPARE(json["accessors"].toArray()[0].toObject()["count"].toInt(), 9);
    }

    void givesOneModelPerColourOfACreature() {
        QTemporaryDir dir;
        for (const char* name : {"E40.TEX", "E41.TEX"}) {
            QVERIFY(write(dir.filePath(name), archive({
                {1, numberedTiles(), 0x01000380, size(64, 256)},
                {2, redPalette(), 0x01ff0000, size(256, 1)},
            })));
        }
        const QString path = dir.filePath("E40.DAT");
        QVERIFY(write(path, archive({{5, packLiterals(mesh()), MESH_ADDRESS}})));
        QCOMPARE(ArchiveUnpacker(path.toStdString()).unpack(), 0);

        QCOMPARE(QDir(dir.path()).entryList({"*.glb"}),
                 QStringList({"E40.DAT.model.0.E40.glb", "E40.DAT.model.0.E41.glb"}));
    }
};

QTEST_GUILESS_MAIN(ModelsTest)
#include "tst_models.moc"
