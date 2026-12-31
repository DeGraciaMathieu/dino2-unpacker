#include <QtTest>

#include "Fixtures.h"
#include "unpacker/DC2ModelExtractor.h"
#include "unpacker/StageDBSUnpacker.h"

/// Optional checks against a real copy of the game, see DC2_DATA_DIR in the README.
class GameFilesTest : public QObject {
    Q_OBJECT

    QTemporaryDir dir;
    QDir data;

    QStringList copy(const QString& pattern) {
        QStringList paths;
        for (const QString& name : data.entryList({pattern}, QDir::Files)) {
            const QString path = dir.filePath(name);
            if (QFile::copy(data.filePath(name), path)) paths.append(path);
        }
        return paths;
    }

private slots:
    void initTestCase() {
        const QString path = qEnvironmentVariable("DC2_DATA_DIR");
        if (path.isEmpty()) QSKIP("DC2_DATA_DIR is not set");
        data = QDir(path);
        QVERIFY2(data.exists(), "DC2_DATA_DIR does not exist");
    }

    void everyStageHasBackgrounds() {
        const QStringList stages = copy("ST*.DBS");
        QVERIFY(!stages.isEmpty());

        for (const QString& path : stages) {
            StageDBSUnpacker(path.toStdString()).unpack();
            const QDir output(path + "_jpgs");
            QVERIFY2(!output.entryList(QDir::Files).isEmpty(), qPrintable(path));
            for (const QString& name : output.entryList(QDir::Files)) {
                QVERIFY2(Fixtures::read(output.filePath(name)).contains(QByteArray::fromHex("ffd9")),
                         qPrintable(path + ": " + name + " has no end marker"));
            }
        }
    }

    void everyEnemyModelIsDecompressed() {
        const QStringList enemies = copy("E??.DAT");
        QVERIFY(!enemies.isEmpty());

        for (const QString& path : enemies) {
            QCOMPARE(DC2ModelExtractor::extract(path.toStdString()), 0);
            QVERIFY2(QFile::exists(path + ".model.0.decompressed"), qPrintable(path));
        }
    }
};

QTEST_GUILESS_MAIN(GameFilesTest)
#include "tst_gamefiles.moc"
