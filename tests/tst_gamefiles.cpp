#include <QtTest>

#include "Fixtures.h"
#include "archive/Archive.h"
#include "model/Model.h"
#include "stage/Stage.h"
#include "unpacker/ArchiveUnpacker.h"
#include "unpacker/StageDBSUnpacker.h"

/// Optional checks against a real copy of the game, see DC2_DATA_DIR in the README.
class GameFilesTest : public QObject {
    Q_OBJECT

    QDir data;

private slots:
    void initTestCase() {
        const QString path = qEnvironmentVariable("DC2_DATA_DIR");
        if (path.isEmpty()) QSKIP("DC2_DATA_DIR is not set");
        data = QDir(path);
        QVERIFY2(data.exists(), "DC2_DATA_DIR does not exist");
    }

    void everyStageIsReadToTheEnd() {
        int backgrounds = 0, layered = 0, sprites = 0;
        for (const QString& name : data.entryList({"ST*.DBS"}, QDir::Files)) {
            const Bytes file = Archive::readFile(data.filePath(name).toStdString());
            std::size_t offset = 0;
            while (const auto archive = Archive::parse(file, offset)) offset = archive->end;
            QCOMPARE(offset, file.size());

            for (const auto& background : StageDBSUnpacker::read(file)) {
                ++backgrounds;
                layered += !background.overlay.isNull();
                sprites += !background.sprites.isNull();
                const Bytes& jpeg = background.jpeg;
                QVERIFY2(jpeg.size() > 4 && jpeg[0] == 0xff && jpeg[1] == 0xd8, qPrintable(name));
                QVERIFY2(jpeg[jpeg.size() - 2] == 0xff && jpeg.back() == 0xd9, qPrintable(name));
            }
        }
        QVERIFY(sprites > 0);
        qInfo() << sprites << "with sprites";
        qInfo() << backgrounds << "backgrounds," << layered << "with scenery in front";
        QVERIFY(backgrounds > 0 && layered > 0);
    }

    /// The whole game goes through the reader: no texture may be left behind.
    void everyArchiveIsExtracted() {
        int archives = 0, textures = 0, extracted = 0, musics = 0;
        for (const QString& name : data.entryList({"*.DAT", "*.TEX"}, QDir::Files)) {
            const Bytes file = Archive::readFile(data.filePath(name).toStdString());
            if (!Archive::isArchive(file)) continue;
            ++archives;
            const auto archive = Archive::parse(file);
            QVERIFY2(archive.has_value(), qPrintable(name));
            for (const Archive::Entry& entry : archive->entries) {
                textures += entry.isTexture();
                musics += entry.type == Archive::Music;
            }

            QTemporaryDir output;
            const QString path = output.filePath(name);
            QVERIFY(QFile::copy(data.filePath(name), path));
            QCOMPARE(ArchiveUnpacker(path.toStdString()).unpack(), 0);
            extracted += QDir(output.path()).entryList({"*.texture.*.png"}).size();
        }
        qInfo() << archives << "archives," << textures << "textures," << musics << "musics";
        QVERIFY(archives > 0);
        QCOMPARE(extracted, textures);
    }

    /// Each stage must have as many cameras as backgrounds, and closed walls.
    void everyStageMatchesItsBackgrounds() {
        int stages = 0, texts = 0, hiddenTexts = 0, hiddenCameras = 0;
        std::size_t cameras = 0, walls = 0, zones = 0;
        for (const QString& name : data.entryList({"ST*.DAT"}, QDir::Files)) {
            const auto archive = Archive::parse(Archive::readFile(data.filePath(name).toStdString()));
            QVERIFY(archive.has_value());
            for (const Archive::Entry& entry : archive->entries) {
                if (entry.type != Archive::PackedData || entry.address != Stage::ADDRESS) continue;
                const auto stage = Stage::parse(entry.data);
                QVERIFY2(stage.has_value(), qPrintable(name));
                const QString pictures = data.filePath(QString(name).replace(".DAT", ".DBS"));
                QCOMPARE(stage->cameras.size(), StageDBSUnpacker::read(Archive::readFile(pictures.toStdString())).size());
                for (const auto& wall : stage->walls) QVERIFY2(wall.points.front() == wall.points.back(), qPrintable(name));
                for (const auto& zone : stage->zones) QVERIFY2(std::size_t(zone.camera) < stage->cameras.size(), qPrintable(name));
                ++stages;
                QVERIFY2(stage->script.has_value(), qPrintable(name));
                for (const auto& text : stage->script->texts) (text.shown ? texts : hiddenTexts)++;
                for (const auto& camera : stage->cameras) hiddenCameras += !camera.shown;
                cameras += stage->cameras.size();
                walls += stage->walls.size();
                zones += stage->zones.size();
            }
        }
        qInfo() << stages << "stages," << cameras << "cameras," << walls << "walls," << zones << "zones";
        qInfo() << texts << "texts," << hiddenTexts << "that nothing shows," << hiddenCameras << "cameras never used";
        QVERIFY(stages > 0);
    }

    void everyModelIsFound() {
        int models = 0, creatures = 0;
        std::size_t animations = 0;
        for (const QString& name : data.entryList({"*.DAT"}, QDir::Files)) {
            const auto archive = Archive::parse(Archive::readFile(data.filePath(name).toStdString()));
            if (!archive) continue;
            for (const Archive::Entry& entry : archive->entries) {
                if (entry.type != Archive::PackedData) continue;
                animations += Model::findAnimations(entry.data).size();
                for (const Model& model : Model::findAll(entry.data, entry.address)) {
                    ++models;
                    creatures += model.animations.size() > 1;
                }
            }
        }
        qInfo() << models << "models," << creatures << "with several animations," << animations
                << "animations";
        QVERIFY(models > 0 && creatures > 0);
    }
};

QTEST_GUILESS_MAIN(GameFilesTest)
#include "tst_gamefiles.moc"
