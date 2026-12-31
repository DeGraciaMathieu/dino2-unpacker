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

    void mapsHaveSixteenColoursAndTwoLevels() {
        const QByteArray level(256 * 128, '\x21'), upper(256 * 128, '\x33');
        const QString path = unpack("MAP.DAT", level + level + palette() + level + upper + palette());

        QCOMPARE(QDir(path + "_pngs").entryList(QDir::Files), QStringList({"0.png", "1.png", "1.upper.png"}));
        const QImage png(path + "_pngs/1.png");
        QCOMPARE(png.size(), QSize(256, 256));
        QCOMPARE(qRed(png.pixel(0, 0)), 1 * 255 / 31);
        QCOMPARE(qRed(png.pixel(1, 0)), 2 * 255 / 31);
        QCOMPARE(qRed(QImage(path + "_pngs/1.upper.png").pixel(0, 0)), 3 * 255 / 31);
    }

    void armoursAndLettersAreReadFromArchives() {
        QByteArray armour(256 * 256, '\0');
        armour[256 * 2 + 5] = 9;
        QByteArray letters(128 * 28 * 28 / 2, '\0');
        letters['A' * 28 * 28 / 2] = '\xf0'; // second pixel of the A
        const QString path = unpack("CORE.DAT", archive({{5, packLiterals(armour + redPalette())}, {7, letters}}));

        QCOMPARE(qRed(QImage(path + ".picture.0.png").pixel(5, 2)), 9 * 255 / 31);
        const QImage font(path + ".font.png");
        QCOMPARE(font.size(), QSize(16 * 28, 8 * 28));
        QCOMPARE(qAlpha(font.pixel(1 * 28 + 1, 4 * 28)), 255);
        QCOMPARE(qAlpha(font.pixel(1 * 28, 4 * 28)), 0);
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
