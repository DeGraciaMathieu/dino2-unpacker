#include <QtTest>

#include <QImage>

#include "Fixtures.h"
#include "archive/VideoMemory.h"
#include "unpacker/ArchiveUnpacker.h"

using namespace Fixtures;

class ArchiveTest : public QObject {
    Q_OBJECT

    QTemporaryDir dir;

    static Bytes bytes(const QByteArray& data) { return Bytes(data.begin(), data.end()); }

    QString unpack(const QString& name, const QList<Entry>& entries) {
        const QString path = dir.filePath(name);
        if (!write(path, archive(entries))) return QString();
        return ArchiveUnpacker(path.toStdString()).unpack() == 0 ? path : QString();
    }

private slots:
    void extractsPlainAndPackedTextures() {
        const QString path = unpack("CORE.DAT", {
            {1, numberedTiles(), 0, size(64, 256)},
            {2, redPalette(), 0, size(256, 1)},
            {3, QByteArray(SECTOR + 1, 'x')}, // the next payload starts at the next sector
            {6, packLiterals(numberedTiles()), 0, size(64, 256)},
            {2, redPalette(), 0, size(256, 1)},
        });
        QVERIFY(!path.isEmpty());

        for (const char* name : {".texture.0.png", ".texture.1.png"}) {
            const QImage png(path + name);
            QCOMPARE(png.size(), QSize(128, 256));
            QCOMPARE(qRed(png.pixel(64, 0)), 255 / 31);
            QCOMPARE(qRed(png.pixel(0, 32)), 2 * 255 / 31);
            QCOMPARE(qRed(png.pixel(127, 255)), 15 * 255 / 31);
        }
    }

    void extractsSixteenColourTextures() {
        const QString path = unpack("SMALL.DAT", {
            {1, chunk(0x21), 0, size(32, 32)}, // two pixels per byte: colours 1 then 2
            {2, redPalette().left(32), 0, size(16, 1)},
        });
        const QImage png(path + ".texture.0.png");

        QCOMPARE(png.size(), QSize(128, 32));
        QCOMPARE(qRed(png.pixel(0, 0)), 255 / 31);
        QCOMPARE(qRed(png.pixel(1, 0)), 2 * 255 / 31);
    }

    void pairsTexturesStoredBeforeTheirPalettes() {
        const QByteArray blue = [] {
            QByteArray data;
            for (int i = 0; i < 256; ++i) appendU16(data, 0x7c00);
            return data;
        }();
        const QString path = unpack("ROW.DAT", {
            {1, chunk(1), 0, size(32, 32)},
            {1, chunk(1), 0, size(32, 32)},
            {2, redPalette(), 0, size(256, 1)},
            {2, blue, 0, size(256, 1)},
            {1, chunk(0xff), 0, size(32, 32)}, // no palette at all
        });

        QCOMPARE(QImage(path + ".texture.0.png").pixel(0, 0), qRgb(255 / 31, 0, 0));
        QCOMPARE(QImage(path + ".texture.1.png").pixel(0, 0), qRgb(0, 0, 255));
        QCOMPARE(QImage(path + ".texture.2.png").pixel(0, 0), qRgb(255, 255, 255));
    }

    void firstColourIsTransparent() {
        QCOMPARE(qAlpha(VideoMemory::colour(0)), 0);
        QCOMPARE(VideoMemory::colour(0x7c00), qRgb(0, 0, 255));
    }

    void extractsScreensAndMusic() {
        QByteArray screen;
        for (int i = 0; i < 320 * 240; ++i) appendU16(screen, i == 320 ? 0x03e0 : 0);
        const QString path = unpack("TITLE.DAT", {{5, packLiterals(screen)}, {4, "mp3 data"}});

        const QImage png(path + ".screen.0.png");
        QCOMPARE(png.size(), QSize(320, 240));
        QCOMPARE(png.pixel(0, 1), qRgb(0, 255, 0));
        QCOMPARE(read(path + ".music.0.mp3"), QByteArray("mp3 data"));
    }

    void findsTheTextureOfAModelInVideoMemory() {
        const auto parsed = Archive::parse(bytes(archive({
            {1, numberedTiles(), 0x01000380, size(64, 256)},
            {2, redPalette(), 0x01ff0000, size(256, 1)},
        })));
        QVERIFY(parsed.has_value());
        VideoMemory memory;
        QVERIFY(!memory.contains(0x9e, 0x7fc0));
        memory.upload(*parsed);

        QVERIFY(memory.contains(0x9e, 0x7fc0));
        const QImage page = memory.page(0x9e, 0x7fc0);
        QCOMPARE(qRed(page.pixel(64, 0)), 255 / 31);
        QCOMPARE(qRed(page.pixel(0, 32)), 2 * 255 / 31);
    }

    void rejectsDamagedFiles() {
        const QByteArray valid = archive({{0, chunk(1)}});

        QVERIFY(!Archive::isArchive(bytes("short")));
        QVERIFY(!Archive::isArchive(bytes(chunk(0))));
        QVERIFY(!Archive::parse(bytes(valid.left(SECTOR + 10))).has_value());
        QVERIFY(!Archive::parse(bytes(archive({{5, QByteArray::fromHex("01410500")}}))).has_value());
    }
};

QTEST_GUILESS_MAIN(ArchiveTest)
#include "tst_archive.moc"
