#include <QtTest>

#include <QImage>

#include "Fixtures.h"
#include "unpacker/StageDBSUnpacker.h"

using namespace Fixtures;

class StageDBSTest : public QObject {
    Q_OBJECT

    QTemporaryDir dir;

    static QByteArray emptyList() { return QByteArray(4, '\0'); }

    /// One piece of 18x18 pixels: a green border around red, whose first pixel is transparent.
    static QByteArray piece() {
        QByteArray pixels;
        for (int y = 0; y < 18; ++y) {
            for (int x = 0; x < 18; ++x) {
                const bool border = x == 0 || y == 0 || x == 17 || y == 17;
                appendU16(pixels, border ? 0x83e0 : (x == 1 && y == 1 ? 0x001f : 0x801f));
            }
        }
        return pixels;
    }

private slots:
    void extractsOneCleanJpegPerCamera() {
        const QString path = dir.filePath("ST101.DBS");
        QVERIFY(write(path, archive({{0, emptyList()}, {0, "first jpeg"}}) + archive({{0, emptyList()}, {0, "second"}})));

        QCOMPARE(StageDBSUnpacker(path.toStdString()).unpack(), 0);

        QCOMPARE(QDir(path + "_jpgs").entryList(QDir::Files), QStringList({"00.jpg", "01.jpg"}));
        QCOMPARE(read(path + "_jpgs/00.jpg"), QByteArray("first jpeg"));
        QCOMPARE(read(path + "_jpgs/01.jpg"), QByteArray("second"));
    }

    void rebuildsTheSceneryInFrontOfTheCharacters() {
        QByteArray list;
        appendU32(list, 1);
        list.append(char(2)).append(char(3)); // third column, fourth row
        appendU16(list, 354);
        const QString path = dir.filePath("ST102.DBS");
        QVERIFY(write(path, archive({{0, list}, {0, "jpeg"}, {2, redPalette()}, {0, packLiterals(piece())}})));

        QCOMPARE(StageDBSUnpacker(path.toStdString()).unpack(), 0);

        const QImage overlay(path + "_jpgs/00.overlay.png");
        QCOMPARE(overlay.size(), QSize(320, 240));
        QCOMPARE(qAlpha(overlay.pixel(0, 0)), 0);
        QCOMPARE(qAlpha(overlay.pixel(32, 48)), 0);
        QCOMPARE(overlay.pixel(33, 48), qRgb(255, 0, 0)); // the border is not drawn
        QCOMPARE(overlay.pixel(47, 63), qRgb(255, 0, 0));

        const QImage depth = QImage(path + "_jpgs/00.depth.png").convertToFormat(QImage::Format_Grayscale16);
        QCOMPARE(int(reinterpret_cast<const quint16*>(depth.constScanLine(48))[33]), 354);
        QCOMPARE(int(reinterpret_cast<const quint16*>(depth.constScanLine(48))[32]), 0);
    }

    void keepsTheSpritesOfTheShip() {
        QByteArray pixels(256 * 32, '\0');
        pixels[256 + 3] = 7;
        const QString path = dir.filePath("ST000.DBS");
        QVERIFY(write(path, archive({{0, emptyList()}, {0, "jpeg"}, {2, redPalette()},
                                     {8, packLiterals(pixels), 0, size(128, 32)}})));

        QCOMPARE(StageDBSUnpacker(path.toStdString()).unpack(), 0);

        const QImage sprites(path + "_jpgs/00.sprites.png");
        QCOMPARE(sprites.size(), QSize(256, 32));
        QCOMPARE(sprites.pixel(3, 1), qRgb(7 * 255 / 31, 0, 0));
        QCOMPARE(qAlpha(sprites.pixel(3, 0)), 0);
    }

    void failsOnUnknownContent() {
        const QString path = dir.filePath("ST103.DBS");
        QVERIFY(write(path, chunk(0)));
        QCOMPARE(StageDBSUnpacker(path.toStdString()).unpack(), 1);
    }
};

QTEST_GUILESS_MAIN(StageDBSTest)
#include "tst_stagedbs.moc"
