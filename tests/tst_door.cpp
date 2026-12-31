#include <QtTest>

#include <QImage>

#include "Fixtures.h"
#include "unpacker/DoorUnpacker.h"

using namespace Fixtures;

class DoorTest : public QObject {
    Q_OBJECT

    QTemporaryDir dir;

    QString door(const QString& name, const QList<Entry>& entries, int expectedResult = 0) {
        const QString path = dir.filePath(name);
        if (!write(path, archive(entries))) return QString();
        return DoorUnpacker(path.toStdString()).unpack() == expectedResult ? path : QString();
    }

    static Entry texture() { return {1, numberedTiles(), 0, 64 | (256 << 16)}; }
    static Entry palette() { return {2, redPalette()}; }
    static Entry model() { return {5, packLiterals(mesh()), MESH_ADDRESS}; }

private slots:
    void exportsMesh() {
        const QString path = door("DOOR00.DAT", {texture(), palette(), model()});
        QVERIFY(!path.isEmpty());
        const QByteArray obj = read(path + ".data.model.uvshift.obj");

        QCOMPARE(objLines(obj, "v"), QList<QByteArray>({"v 0 0 0", "v 1 0 0", "v 0 -0.5 0", "v 1 -0.5 0.25"}));
        QCOMPARE(objLines(obj, "vn").first(), QByteArray("vn 0 0 1"));
        // The quad is stored as a strip and written as a perimeter.
        QCOMPARE(objLines(obj, "f"), QList<QByteArray>({"f 1/1/1 2/2/2 3/3/3", "f 1/4/1 2/5/2 4/6/4 3/7/3"}));
        // The UVs of a triangle are shifted by one corner.
        QCOMPARE(objLines(obj, "vt").first(), QByteArray("vt 0.500000 1.000000"));
    }

    void reordersTextureTiles() {
        const QString path = door("DOOR01.DAT", {texture(), palette(), model()});
        QVERIFY(!path.isEmpty());

        const QImage png(path + ".texture.tiled.png");
        QCOMPARE(png.size(), QSize(128, 256));
        QCOMPARE(qRed(png.pixel(0, 0)), to8Bit(0));
        QCOMPARE(qRed(png.pixel(64, 0)), to8Bit(1));
        QCOMPARE(qRed(png.pixel(0, 32)), to8Bit(2));
        QCOMPARE(qRed(png.pixel(127, 255)), to8Bit(15));
    }

    void linksMeshToItsTexture() {
        const QString path = door("DOOR02.DAT", {texture(), palette(), model()});
        QVERIFY(!path.isEmpty());

        QVERIFY(read(path + ".data.model.uvshift.obj").contains("mtllib DOOR02.DAT.data.model.uvshift.obj.mtl"));
        QVERIFY(read(path + ".data.model.uvshift.obj.mtl").contains("map_Kd DOOR02.DAT.texture.tiled.png"));
    }

    void failsWithoutModel() {
        QVERIFY(!door("DOOR03.DAT", {texture(), palette()}, 1).isEmpty());
    }

    void failsOnEmptyArchive() {
        QVERIFY(!door("DOOR04.DAT", {}, 1).isEmpty());
    }
};

QTEST_GUILESS_MAIN(DoorTest)
#include "tst_door.moc"
