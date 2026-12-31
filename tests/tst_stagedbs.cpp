#include <QtTest>

#include "Fixtures.h"
#include "unpacker/StageDBSUnpacker.h"

using namespace Fixtures;

class StageDBSTest : public QObject {
    Q_OBJECT

    QTemporaryDir dir;

    static QByteArray jpeg(const QByteArray& content) {
        return padToSector(QByteArray::fromHex("ffd8ffe000104a4649460001") + content);
    }

private slots:
    void extractsOneJpegPerCameraAngle() {
        const QString path = dir.filePath("ST101.DBS");
        const QByteArray first = jpeg(QByteArray(3000, 'a')); // spans two sectors
        const QByteArray second = jpeg("b");
        QVERIFY(write(path, first + second));

        StageDBSUnpacker(path.toStdString()).unpack();

        QCOMPARE(QDir(path + "_jpgs").entryList(QDir::Files), QStringList({"00.jpg", "01.jpg"}));
        QCOMPARE(read(path + "_jpgs/00.jpg"), first);
        QCOMPARE(read(path + "_jpgs/01.jpg"), second);
    }

    void skipsDataBeforeTheFirstJpeg() {
        const QString path = dir.filePath("ST102.DBS");
        QVERIFY(write(path, chunk(0) + jpeg("a")));

        StageDBSUnpacker(path.toStdString()).unpack();

        QCOMPARE(read(path + "_jpgs/00.jpg"), jpeg("a"));
    }
};

QTEST_GUILESS_MAIN(StageDBSTest)
#include "tst_stagedbs.moc"
