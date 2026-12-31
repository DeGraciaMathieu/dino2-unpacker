#include "ArchiveUnpacker.h"

#include <algorithm>
#include <filesystem>

#include "../archive/VideoMemory.h"
#include "../model/GltfWriter.h"
#include "../stage/Stage.h"

namespace {

bool save(const QImage& image, const std::string& path) {
    if (!image.save(QString::fromStdString(path), "PNG")) {
        std::cout << "[ERROR] Cannot write " << path << '\n';
        return false;
    }
    std::cout << "[INFO] Saved " << path << '\n';
    return true;
}

/// For the few textures whose palette comes from another file.
const Archive::Entry& greyscale() {
    static const Archive::Entry palette = [] {
        Archive::Entry entry{Archive::Palette, 0, 256, 1, Bytes(512)};
        for (unsigned i = 1; i < 256; ++i) {
            const unsigned level = i / 8, value = level | level << 5 | level << 10 | 0x8000;
            entry.data[i * 2] = value & 0xff;
            entry.data[i * 2 + 1] = value >> 8;
        }
        return entry;
    }();
    return palette;
}

struct Skin {
    std::string name; ///< empty when the texture is in the same file as the model
    VideoMemory memory;
};

/// Creatures, weapons and characters have their textures in other files.
std::vector<std::string> textureFiles(const std::string& name) {
    std::vector<std::string> files;
    if (name.size() == 7 && name[0] == 'E') {
        // The same creature exists in several colours.
        for (char variant : {'0', '1', '2', '3'}) files.push_back({'E', name[1], variant, '.', 'T', 'E', 'X'});
    } else if (name.size() == 12 && name.rfind("WEP_P", 0) == 0) {
        files.push_back(std::string("WP") + name[5] + name[7] + "A.DAT");
    } else if (name.size() == 12 && name.rfind("KOF_P", 0) == 0) {
        for (const char* extension : {".TEX", ".DAT"}) {
            files.push_back(std::string("E") + name[5] + name[6] + extension);
            files.push_back(std::string("E") + name[5] + "0" + extension);
        }
    } else if (name == "M_TITLE.DAT") {
        files.push_back("M_P02.TEX");
    }
    return files;
}

std::vector<Skin> findSkins(const std::string& filename, const Archive& archive) {
    const std::filesystem::path path(filename);
    const std::string name = path.filename().string();
    std::vector<Skin> skins(1);
    skins[0].memory.upload(archive);
    std::vector<std::string> files = textureFiles(name);
    for (const char* shared : {"CORE.DAT", "WP00A.DAT", "WP10A.DAT"}) files.push_back(shared);
    for (const std::string& file : files) {
        const auto textures = Archive::parse(Archive::readFile((path.parent_path() / file).string()));
        if (!textures) continue;
        Skin skin{std::filesystem::path(file).stem().string(), {}};
        skin.memory.upload(*textures);
        skins.push_back(std::move(skin));
    }
    return skins;
}

} // namespace

ArchiveUnpacker::ArchiveUnpacker(std::string filename) : Unpacker(filename) {}

int ArchiveUnpacker::unpack() {
    const auto archive = Archive::parse(Archive::readFile(filename));
    if (!archive) {
        std::cout << "[ERROR] " << filename << " is not a valid archive\n";
        return 1;
    }

    bool saved = true;
    int textures = 0, screens = 0, musics = 0, linears = 0;
    const bool isStage = std::filesystem::path(filename).filename().string().rfind("ST", 0) == 0;

    // Textures usually alternate with their palette, but some files store
    // several textures in a row, then their palettes in the same order.
    std::vector<const Archive::Entry*> pictures, palettes;
    const auto flush = [&] {
        for (std::size_t i = 0; i < pictures.size(); ++i) {
            const Archive::Entry& palette =
                palettes.empty() ? greyscale() : *palettes[std::min(i, palettes.size() - 1)];
            saved &= save(VideoMemory::picture(*pictures[i], palette),
                          filename + ".texture." + std::to_string(textures++) + ".png");
        }
        pictures.clear();
        palettes.clear();
    };

    for (const Archive::Entry& entry : archive->entries) {
        if (entry.isTexture()) {
            if (!palettes.empty()) flush();
            pictures.push_back(&entry);
        } else if (entry.isPalette()) {
            palettes.push_back(&entry);
        } else if (entry.isScreen()) {
            saved &= save(VideoMemory::screen(entry.data), filename + ".screen." + std::to_string(screens++) + ".png");
        } else if (entry.isPicture()) {
            const Bytes palette(entry.data.end() - 512, entry.data.end());
            saved &= save(VideoMemory::linear(entry.data, 256, 256, palette),
                          filename + ".picture." + std::to_string(linears++) + ".png");
        } else if (entry.type == Archive::Font) {
            saved &= save(VideoMemory::font(entry.data), filename + ".font.png");
        } else if (isStage && entry.type == Archive::PackedData && entry.address == Stage::ADDRESS) {
            const auto stage = Stage::parse(entry.data);
            if (!stage) {
                std::cout << "[WARNING] Unknown stage layout in " << filename << '\n';
                continue;
            }
            const std::string path = filename + ".stage.json";
            const QByteArray json = stage->toJson();
            std::ofstream file(path, std::ios::binary);
            file.write(json.constData(), json.size());
            saved &= static_cast<bool>(file);
            std::cout << "[INFO] Saved " << path << '\n';
        } else if (entry.type == Archive::Music) {
            const std::string path = filename + ".music." + std::to_string(musics++) + ".mp3";
            std::ofstream file(path, std::ios::binary);
            file.write(reinterpret_cast<const char*>(entry.data.data()), entry.data.size());
            saved &= static_cast<bool>(file);
            std::cout << "[INFO] Saved " << path << '\n';
        }
    }
    flush();
    return saveModels(*archive) && saved ? 0 : 1;
}

bool ArchiveUnpacker::saveModels(const Archive& archive) {
    const std::string name = std::filesystem::path(filename).filename().string();
    const bool isCreature = name.size() == 7 && name[0] == 'E';
    std::vector<Skin> skins;
    std::vector<Model::Animation> others;
    bool saved = true;
    int count = 0;
    for (const Archive::Entry& entry : archive.entries) {
        if (entry.type != Archive::PackedData) continue;
        const std::vector<Model> models = Model::findAll(entry.data, entry.address);
        for (const Model& model : models) {
            if (skins.empty()) skins = findSkins(filename, archive);
            const std::string base = filename + ".model." + std::to_string(count++);
            const auto write = [&](const QImage& texture, const std::string& path) {
                saved &= GltfWriter::write(model, texture, path);
                std::cout << "[INFO] Saved " << path << " (" << model.triangles.size() << " triangles, "
                          << model.bones.size() << " bones, " << model.animations.size() << " animations)\n";
            };

            bool textured = false;
            for (const Skin& skin : skins) {
                if (!skin.memory.contains(model.texturePage, model.palette)) continue;
                // Only creatures have variants: elsewhere the first match is the right one.
                if (textured && (!isCreature || skin.name[0] != 'E')) break;
                write(skin.memory.page(model.texturePage, model.palette),
                      base + (isCreature && !skin.name.empty() ? "." + skin.name : "") + ".glb");
                textured = true;
            }
            if (!textured) write(QImage(), base + ".glb");
        }

        for (Model::Animation& animation : Model::findAnimations(entry.data)) {
            const std::size_t bones = animation[0].rotations.size();
            const bool used = std::any_of(models.begin(), models.end(),
                                          [&](const Model& model) { return model.bones.size() == bones; });
            if (!used) others.push_back(std::move(animation));
        }
    }
    return saveOtherAnimations(others) && saved;
}

bool ArchiveUnpacker::saveOtherAnimations(const std::vector<Model::Animation>& others) {
    // Cutscenes, and the attacks of the creatures, move characters stored in
    // other files. They are recognised by their number of bones.
    static const struct {
        std::size_t bones;
        const char *model, *texture, *name;
    } characters[] = {{15, "WEP_P000.DAT", "WP00A.DAT", "regina"},
                      {14, "WEP_P20A.DAT", "WEP_P20A.DAT", "diver"},
                      {21, "E00.DAT", "E00.TEX", "raptor"}};

    const std::filesystem::path directory = std::filesystem::path(filename).parent_path();
    bool saved = true;
    for (const auto& character : characters) {
        std::vector<Model::Animation> animations;
        for (const Model::Animation& animation : others) {
            if (animation[0].rotations.size() == character.bones) animations.push_back(animation);
        }
        if (animations.empty()) continue;
        const auto archive = Archive::parse(Archive::readFile((directory / character.model).string()));
        const auto textures = Archive::parse(Archive::readFile((directory / character.texture).string()));
        if (!archive || !textures) continue;
        VideoMemory memory;
        memory.upload(*archive);
        memory.upload(*textures);
        for (const Archive::Entry& entry : archive->entries) {
            for (Model& model : Model::findAll(entry.data, entry.address)) {
                if (model.bones.size() != character.bones) continue;
                model.animations = animations;
                const std::string path = filename + ".animations." + character.name + ".glb";
                saved &= GltfWriter::write(model, memory.page(model.texturePage, model.palette), path);
                std::cout << "[INFO] Saved " << path << " (" << animations.size() << " animations)\n";
            }
        }
    }
    return saved;
}

std::string ArchiveUnpacker::getName() {
    return "ArchiveUnpacker";
}
