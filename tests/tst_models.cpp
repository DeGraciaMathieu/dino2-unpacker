#include <QtTest>

#include <QImage>

#include "Fixtures.h"
#include "unpacker/DC2ModelExtractor.h"

using namespace Fixtures;

class ModelsTest : public QObject {
    Q_OBJECT

    QTemporaryDir dir;

    QString extract(const QString& name, const QList<Entry>& entries) {
        const QString path = dir.filePath(name);
        if (!write(path, archive(entries))) return QString();
        return DC2ModelExtractor::extract(path.toStdString()) == 0 ? path : QString();
    }

private slots:
    void decompressesLiteralsAndBackReferences() {
        // Two literals, then "go back 2 bytes and copy 4", which overlaps itself.
        const QByteArray packed = QByteArray::fromHex("03") + "AB" + QByteArray::fromHex("0220");
        const QString path = extract("E10.DAT", {{5, packed}});
        QVERIFY(!path.isEmpty());

        QCOMPARE(read(path + ".model.0.compressed"), packed);
        QCOMPARE(read(path + ".model.0.decompressed"), QByteArray("ABABAB"));
    }

    void rejectsInvalidBackReference_data() {
        QTest::addColumn<QByteArray>("packed");
        QTest::newRow("before the start of the data") << QByteArray::fromHex("01410500");
        QTest::newRow("null distance") << QByteArray::fromHex("01410000");
        QTest::newRow("truncated") << QByteArray::fromHex("014102");
    }

    void rejectsInvalidBackReference() {
        QFETCH(QByteArray, packed);
        const QString path = extract("E20.DAT", {{5, packed}});
        QVERIFY(!path.isEmpty());

        QVERIFY(!QFile::exists(path + ".model.0.decompressed"));
    }

    void findsEveryModelAfterOtherEntries() {
        const QString path = extract("E30.DAT", {
            {3, QByteArray(SECTOR + 1, 'x')}, // not aligned: the next payload starts at the next sector
            {5, packLiterals("first")},
            {5, packLiterals("second")},
        });
        QVERIFY(!path.isEmpty());

        QCOMPARE(read(path + ".model.0.decompressed"), QByteArray("first"));
        QCOMPARE(read(path + ".model.1.decompressed"), QByteArray("second"));
    }

    void exportsExperimentalGeometry() {
        const QString path = extract("E40.DAT", {{5, packLiterals(mesh()), MESH_ADDRESS}});
        QVERIFY(!path.isEmpty());

        const QByteArray obj = read(path + ".model.0.experimental.obj");
        QCOMPARE(objLines(obj, "v").at(1), QByteArray("v 1000 0 0"));
        QCOMPARE(objLines(obj, "f"), QList<QByteArray>({"f 1 2 3", "f 1 2 4 3"}));
    }

    void exportsResultMeshWithItsTexture() {
        const QString path = extract("RESULT.DAT", {
            {6, packLiterals(numberedTiles())},
            {2, redPalette()},
            {5, packLiterals(mesh()), MESH_ADDRESS},
        });
        QVERIFY(!path.isEmpty());

        const QByteArray obj = read(path + ".model.0.obj");
        QCOMPARE(objLines(obj, "f"), QList<QByteArray>({"f 1/1/1 2/2/2 3/3/3", "f 1/4/1 2/5/2 4/6/4 3/7/3"}));
        QVERIFY(read(path + ".model.0.obj.mtl").contains("map_Kd RESULT.DAT.texture.0.tiled.png"));

        const QImage png(path + ".texture.0.tiled.png");
        QCOMPARE(png.size(), QSize(128, 256));
        QCOMPARE(qRed(png.pixel(64, 0)), 255 / 31);
        QCOMPARE(qRed(png.pixel(0, 32)), 2 * 255 / 31);
    }

    void failsOnMissingFile() {
        QCOMPARE(DC2ModelExtractor::extract(dir.filePath("MISSING.DAT").toStdString()), 1);
    }
};

QTEST_GUILESS_MAIN(ModelsTest)
#include "tst_models.moc"
