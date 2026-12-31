#include <QtTest>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "Fixtures.h"
#include "stage/Stage.h"

using namespace Fixtures;

class StageTest : public QObject {
    Q_OBJECT

    static QByteArray shorts(const QList<int>& values) {
        QByteArray data;
        for (int value : values) appendU16(data, static_cast<quint16>(value));
        return data;
    }

    /// One camera, a triangular wall and one zone.
    static Bytes block() {
        const QByteArray cameras = shorts({0, 0, 1, 0, 0, 0, 0, 0, -2001, -2406, 6136, 246, 3709, -45, 8090, 0});
        const QByteArray walls = shorts({1, 0, 0, 0, 12, 0, 0x0341, 0, 0x30, 0, 1, 0, 0, 0, 1, 0, // header, levels, attributes
                                         0, 0, 100, 0, 0, -100, 0, 0});
        const QByteArray zones = shorts({1, 0, 1, 0, 0, 4, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16});
        QByteArray data;
        const quint32 start = Stage::ADDRESS + 48;
        for (int section = 0; section < 12; ++section) {
            appendU32(data, section == 9   ? start
                            : section == 2 ? start + cameras.size()
                            : section == 3 ? start + cameras.size() + walls.size()
                                           : 0);
        }
        data += cameras + walls + zones;
        return Bytes(data.begin(), data.end());
    }

private slots:
    void readsCamerasWallsAndZones() {
        const auto stage = Stage::parse(block());
        QVERIFY(stage.has_value());

        QCOMPARE(stage->cameras.size(), std::size_t(1));
        QCOMPARE(stage->cameras[0].position[2], 6136);
        QCOMPARE(stage->cameras[0].target[0], 3709);
        QCOMPARE(stage->cameras[0].focal, 246);
        QCOMPARE(stage->walls.size(), std::size_t(1));
        QCOMPARE(stage->walls[0].points.size(), std::size_t(4));
        QCOMPARE(stage->walls[0].points[2][1], -100);
        QCOMPARE(stage->walls[0].levels, 0x30);
        QCOMPARE(stage->walls[0].solid, std::vector<bool>({true, false, true}));
        QCOMPARE(stage->zones[0].level, 4);
        QCOMPARE(stage->zones[0].leave[3][1], 16);
    }

    void writesJson() {
        const QJsonObject json = QJsonDocument::fromJson(Stage::parse(block())->toJson()).object();
        QCOMPARE(json["cameras"].toArray()[0].toObject()["focal"].toInt(), 246);
        QCOMPARE(json["zones"].toArray()[0].toObject()["enter"].toArray().size(), 4);
    }

    void rejectsTruncatedBlocks() {
        const Bytes whole = block();
        for (std::size_t size = 0; size < whole.size(); ++size) {
            QVERIFY(!Stage::parse(Bytes(whole.begin(), whole.begin() + size)).has_value());
        }
    }
};

QTEST_GUILESS_MAIN(StageTest)
#include "tst_stage.moc"
