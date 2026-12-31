#include <QtTest>

#include <memory>

#include "Fixtures.h"
#include "UnpackerChooser.h"

class UnpackerChooserTest : public QObject {
    Q_OBJECT

    // The directory name must not influence the choice.
    QTemporaryDir dir{QDir::tempPath() + "/DOOR_WP_XXXXXX"};

private slots:
    void recognisesArchivesByTheirContent() {
        const QString path = dir.filePath("ANYTHING.DAT");
        QVERIFY(Fixtures::write(path, Fixtures::archive({{0, "data"}})));

        const std::unique_ptr<Unpacker> chosen(UnpackerChooser::getUnpackerByFilename(path.toStdString()));
        QCOMPARE(QString::fromStdString(chosen->getName()), QString("ArchiveUnpacker"));
    }

    void choosesUnpackerFromFilename_data() {
        QTest::addColumn<QString>("filename");
        QTest::addColumn<QString>("unpacker");

        const QList<QPair<QString, QString>> rows = {
            {"ITEM.DAT", "ItemUnpacker"},
            {"FILE.DAT", "FileUnpacker"},
            {"DOOR00.DAT", "DoorUnpacker"},
            {"M_SEL0.PXL", "PXLUnpacker"},
            {"ST101.DBS", "StageDBSUnpacker"},
            {"WEP_P00.DAT", "WEPUnpacker"},
            {"RESULT.DAT", "ModelUnpacker"},
            {"E10.DAT", "ModelUnpacker"},
            {"CORE00.DAT", "DechunkerUnpacker"},
            {"ENDING.DAT", "DechunkerUnpacker"},
            {"M_RESULT.DAT", "DechunkerUnpacker"},
            {"ST101.DAT", "DechunkerUnpacker"},
        };
        for (const auto& row : rows) {
            QTest::newRow(qPrintable(row.first)) << row.first << row.second;
        }
    }

    void choosesUnpackerFromFilename() {
        QFETCH(QString, filename);
        QFETCH(QString, unpacker);

        const QString path = dir.filePath(filename);
        QVERIFY(Fixtures::write(path, Fixtures::chunk(0)));

        const std::unique_ptr<Unpacker> chosen(UnpackerChooser::getUnpackerByFilename(path.toStdString()));
        QCOMPARE(QString::fromStdString(chosen->getName()), unpacker);
    }
};

QTEST_GUILESS_MAIN(UnpackerChooserTest)
#include "tst_unpackerchooser.moc"
