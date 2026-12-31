#include <QtTest>

#include "Fixtures.h"
#include "dechunker.h"

using namespace Fixtures;

class DechunkerTest : public QObject {
    Q_OBJECT

    QTemporaryDir dir;

    std::string file(const QByteArray& data) {
        const QString path = dir.filePath("TEST.DAT");
        return write(path, data) ? path.toStdString() : std::string();
    }

private slots:
    void splitsFileIntoSectors() {
        Dechunker dechunker(file(chunk(1) + chunk(2) + chunk(3)));
        dechunker.dechunk();

        QCOMPARE(dechunker.getChunkSize(), 2048u);
        QCOMPARE(dechunker.getNumberOfChunks(), std::size_t(3));
        QCOMPARE(QByteArray(dechunker.getChunkAt(1), SECTOR), chunk(2));
    }

    void dechunkingTwiceKeepsTheSameChunks() {
        Dechunker dechunker(file(chunk(1) + chunk(2)));
        dechunker.dechunk();
        dechunker.dechunk();

        QCOMPARE(dechunker.getNumberOfChunks(), std::size_t(2));
    }

    void ignoresTrailingPartialSector() {
        Dechunker dechunker(file(chunk(1) + "partial"));
        dechunker.dechunk();

        QCOMPARE(dechunker.getNumberOfChunks(), std::size_t(1));
    }

    void returnsNullPastTheEnd() {
        Dechunker dechunker(file(chunk(1)));
        dechunker.dechunk();

        QVERIFY(dechunker.getChunkAt(1) == nullptr);
    }

    void savesChunksToDisk() {
        const std::string path = file(chunk(1) + chunk(2));
        Dechunker(path).saveChunksToDisk();

        const QString output = QString::fromStdString(path) + "_chunks/";
        QCOMPARE(read(output + "0.chunk"), chunk(1));
        QCOMPARE(read(output + "1.chunk"), chunk(2));
    }

    void missingFileHasNoChunks() {
        Dechunker dechunker(dir.filePath("MISSING.DAT").toStdString());
        dechunker.dechunk();

        QCOMPARE(dechunker.getNumberOfChunks(), std::size_t(0));
    }
};

QTEST_GUILESS_MAIN(DechunkerTest)
#include "tst_dechunker.moc"
