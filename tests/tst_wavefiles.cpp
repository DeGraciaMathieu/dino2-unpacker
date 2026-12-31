#include <QtTest>

#include "Fixtures.h"
#include "unpacker/DechunkerUnpacker.h"
#include "unpacker/WEPUnpacker.h"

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
        const QString path = dir.filePath("KNOWN_BUG.DAT");
        QVERIFY(write(path, padToSector("R" + wave("sound"))));

        const int found = DechunkerUnpacker(path.toStdString()).findAndExtractRIFFFiles();

        QEXPECT_FAIL("", "Known bug: the scan does not go back after reading a false start", Continue);
        QCOMPARE(found, 1);
    }

    void weaponDataAfterTheSoundsIsCopiedUnchanged() {
        const QString path = dir.filePath("WEP_P00.DAT");
        // 0x0a is what a file opened in text mode alters on Windows.
        const QByteArray data = chunk(0x0a);
        QVERIFY(write(path, padToSector(wave("bang")) + data));

        {
            WEPUnpacker unpacker(path.toStdString());
            unpacker.findAndExtractRIFFFiles();
            unpacker.unpack();
        } // the .data file is flushed when the unpacker is destroyed

#ifdef Q_OS_WIN
        QEXPECT_FAIL("", "Known bug: the .data file is opened in text mode", Continue);
#endif
        QCOMPARE(read(path + ".data"), data);
    }
};

QTEST_GUILESS_MAIN(WaveFilesTest)
#include "tst_wavefiles.moc"
