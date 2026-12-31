#include <QtTest>

#include "Fixtures.h"
#include "unpacker/DechunkerUnpacker.h"

using namespace Fixtures;

class WaveFilesTest : public QObject {
    Q_OBJECT

    QTemporaryDir dir;

    static QByteArray wave(const QByteArray& content) {
        QByteArray data("RIFF");
        appendU32(data, static_cast<quint32>(content.size()) + 4);
        return data + "WAVE" + content;
    }

private slots:
    void extractsEveryWaveFile() {
        const QString path = dir.filePath("ENDING.DAT");
        const QByteArray first = wave("first sound");
        const QByteArray second = wave("second");
        QVERIFY(write(path, chunk(0) + padToSector(first) + padToSector(second)));

        DechunkerUnpacker unpacker(path.toStdString());

        QCOMPARE(unpacker.findAndExtractRIFFFiles(), 2);
        QCOMPARE(read(path + ".0.WAV"), first);
        QCOMPARE(read(path + ".1.WAV"), second);
    }

    void findsNothingInFileWithoutWave() {
        const QString path = dir.filePath("SILENT.DAT");
        QVERIFY(write(path, chunk('R')));

        QCOMPARE(DechunkerUnpacker(path.toStdString()).findAndExtractRIFFFiles(), 0);
    }

    void findsWaveFilePrecededByAnR() {
        const QString path = dir.filePath("RRIFF.DAT");
        QVERIFY(write(path, padToSector("R" + wave("sound"))));

        const int found = DechunkerUnpacker(path.toStdString()).findAndExtractRIFFFiles();

        QCOMPARE(found, 1);
    }
};

QTEST_GUILESS_MAIN(WaveFilesTest)
#include "tst_wavefiles.moc"
