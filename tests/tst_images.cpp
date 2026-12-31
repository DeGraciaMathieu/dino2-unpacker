#include <QtTest>

#include <QImage>

#include <memory>

#include "Fixtures.h"
#include "UnpackerChooser.h"

using namespace Fixtures;

/// Image formats made of 64x32 tiles followed by an RGB555 palette.
class ImagesTest : public QObject {
    Q_OBJECT

    QTemporaryDir dir;

    QString unpack(const QString& name, const QByteArray& data) {
        const QString path = dir.filePath(name);
        if (!write(path, data)) return QString();
        const std::unique_ptr<Unpacker> unpacker(UnpackerChooser::getUnpackerByFilename(path.toStdString()));
        unpacker->unpack();
        return path;
    }

    static QByteArray palette() { return padToSector(redPalette()); }

    /// Red value at the top left corner of the tile found at the given position.
    static int tile(const QImage& image, int column, int row) {
        return qRed(image.pixel(column * 64, row * 32));
    }

private slots:
    void itemImagesAreTwoByTwoTiles() {
        const QByteArray image = numberedTiles(4) + palette();
        const QString path = unpack("ITEM.DAT", image + image);

        for (const char* name : {"0.png", "1.png"}) {
            const QImage png(path + "_pngs/" + name);
            QCOMPARE(png.size(), QSize(128, 64));
            QCOMPARE(tile(png, 0, 0), to8Bit(0));
            QCOMPARE(tile(png, 1, 0), to8Bit(1));
            QCOMPARE(tile(png, 0, 1), to8Bit(2));
            QCOMPARE(tile(png, 1, 1), to8Bit(3));
            // Last pixel of the first tile: no row or column is lost on the way.
            QCOMPARE(qRed(png.pixel(63, 31)), to8Bit(0));
        }
    }

    void fileImagesAreTwoByThreeTiles() {
        const QByteArray image = numberedTiles(6) + palette();
        const QString path = unpack("FILE.DAT", image + image);

        const QImage png(path + "_pngs/1.png");
        QCOMPARE(png.size(), QSize(128, 96));
        QCOMPARE(tile(png, 1, 0), to8Bit(1));
        QCOMPARE(tile(png, 0, 2), to8Bit(4));
        QCOMPARE(tile(png, 1, 2), to8Bit(5));
    }

    void comingIsAFullScreenOfTiles() {
        const QString path = unpack("COMING.DAT", chunk(0) + numberedTiles(150) + palette());

        const QImage png(path + ".png");
        QCOMPARE(png.size(), QSize(640, 480));
        QCOMPARE(tile(png, 9, 0), to8Bit(9));
        QCOMPARE(tile(png, 0, 1), to8Bit(10));
        QCOMPARE(tile(png, 9, 14), to8Bit(149 % 32));
    }

    void entryHasTwelvePortraits() {
        QByteArray data = chunk(0);
        for (int i = 0; i < 12; ++i) data += chunk(i) + chunk(i + 1) + palette();
        const QString path = unpack("ENTRY.DAT", data);

        QCOMPARE(QDir(path + "_pngs").entryList(QDir::Files).size(), 12);
        const QImage png(path + "_pngs/11.png");
        QCOMPARE(png.size(), QSize(64, 64));
        QCOMPARE(tile(png, 0, 0), to8Bit(11));
        QCOMPARE(tile(png, 0, 1), to8Bit(12));
    }

    void smallTextureHasOnePalette() {
        const QString path = unpack("E10.TEX", chunk(31) + numberedTiles(8) + palette());

        const QImage png(path + ".png");
        QCOMPARE(png.size(), QSize(64, 256));
        QCOMPARE(tile(png, 0, 0), to8Bit(0));
        QCOMPARE(tile(png, 0, 7), to8Bit(7));
    }

    void weaponImagesAreAColumnOfTiles() {
        const QString path = unpack("WP00A.DAT", chunk(0) + numberedTiles(32) + palette());

        const QImage png(path + ".png");
        QCOMPARE(png.size(), QSize(64, 1024));
        QCOMPARE(tile(png, 0, 0), to8Bit(0));
        QCOMPARE(tile(png, 0, 31), to8Bit(31));
    }

    void pxlIsARawScreen() {
        QByteArray pixels;
        for (int i = 0; i < 320 * 240; ++i) appendU16(pixels, i == 320 ? 0x7c00 : 0x001f);
        const QString path = unpack("M_SEL0.PXL", pixels);

        const QImage png(path + ".png");
        QCOMPARE(png.size(), QSize(320, 240));
        QCOMPARE(png.pixel(0, 0), qRgb(255, 0, 0));
        QCOMPARE(png.pixel(0, 1), qRgb(0, 0, 255));
    }
};

QTEST_GUILESS_MAIN(ImagesTest)
#include "tst_images.moc"
