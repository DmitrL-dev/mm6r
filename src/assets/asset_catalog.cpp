#include "mm6r/assets/asset_catalog.h"

#include "mm6r/assets/furnishings.h"
#include "mm6r/assets/waystation.h"
#include "mm6r/core/vfs.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/lod_inventory.h"
#include "mm6r/data/lod_sprite.h"
#include "mm6r/data/pcx.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <fstream>
#include <utility>

#include "actor_models.h"

namespace mm6r::assets {

using core::makeError;
using core::Result;

namespace {

constexpr std::string_view kMapStats = "mapstats.txt";
constexpr std::string_view kMonsterTable = "monsters.txt";

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool lessIgnoreCase(std::string_view a, std::string_view b) {
    return std::ranges::lexicographical_compare(a, b, {}, lowerAscii, lowerAscii);
}

bool equalIgnoreCase(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, {}, lowerAscii, lowerAscii);
}

Result<data::LodArchive> openArchive(const core::Vfs& vfs, std::string_view name) {
    return data::openGameArchive(vfs, std::format("data/{}", name));
}

// Names of the entries of `kind`, sorted ignoring case.
std::vector<std::string> namesOf(const data::LodArchive& archive, data::LodEntryKind kind) {
    std::vector<std::string> names;
    for (const auto& info : data::describeEntries(archive, "")) {
        if (info.kind == kind) {
            names.push_back(info.name);
        }
    }
    std::ranges::sort(names, lessIgnoreCase);
    return names;
}

Result<data::Palette> loadPalette(const data::LodArchive& bitmaps, int id) {
    const std::string name = std::format("pal{:03}", id);
    const auto entry = bitmaps.data(name);
    if (!entry) {
        return entry.error();
    }
    return data::decodeLodPalette(entry.value(), name);
}

bool equalsIgnoringCase(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) {
            return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        };
        return lower(x) == lower(y);
    });
}

// The unpacked contents of the data file `name` of an archive.
Result<std::vector<std::byte>> dataFile(const data::LodArchive& archive, const std::string& name) {
    const auto entry = archive.data(name);
    if (!entry) {
        return entry.error();
    }
    return data::unpackDataFile(entry.value(), name);
}

} // namespace

AssetCatalog::AssetCatalog(data::LodArchive bitmaps, data::LodArchive icons, data::LodArchive sprites,
                           data::LodArchive games, data::SpriteFrameTable frames, Tables tables,
                           std::vector<data::VidArchive> videos, MadeImages made)
    : m_bitmaps(std::move(bitmaps)), m_icons(std::move(icons)), m_sprites(std::move(sprites)),
      m_games(std::move(games)), m_frames(std::move(frames)), m_tables(std::move(tables)),
      m_made(std::move(made)), m_videos(std::move(videos)) {
    m_names[static_cast<std::size_t>(Kind::Texture)] = namesOf(m_bitmaps, data::LodEntryKind::Image);
    m_names[static_cast<std::size_t>(Kind::Icon)] = namesOf(m_icons, data::LodEntryKind::Image);
    m_names[static_cast<std::size_t>(Kind::Sprite)] = namesOf(m_sprites, data::LodEntryKind::Sprite);
    for (const auto& entry : m_games.entries()) {
        const std::string_view name = entry.name;
        if (name.size() > 4 && equalIgnoreCase(name.substr(name.size() - 4), ".blv")) {
            m_indoorMaps.emplace_back(name.substr(0, name.size() - 4));
        }
        if (name.size() > 4 && equalIgnoreCase(name.substr(name.size() - 4), ".odm")) {
            m_outdoorMaps.emplace_back(name.substr(0, name.size() - 4));
        }
    }
    std::ranges::sort(m_indoorMaps, lessIgnoreCase);
    std::ranges::sort(m_outdoorMaps, lessIgnoreCase);

    const auto all = m_frames.frames();
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (all[i].first()) {
            m_animations.push_back(i);
        }
    }
    std::ranges::stable_sort(m_animations, [&all](std::size_t a, std::size_t b) {
        return lessIgnoreCase(all[a].group, all[b].group);
    });
}

Result<AssetCatalog> AssetCatalog::open(const std::filesystem::path& gameDir,
                                        const std::filesystem::path& madeDir) {
    core::Vfs vfs;
    if (auto mounted = vfs.mountDirectory(gameDir); !mounted) {
        return mounted.error();
    }
    auto bitmaps = openArchive(vfs, "bitmaps.lod");
    if (!bitmaps) {
        return bitmaps.error();
    }
    auto icons = openArchive(vfs, "icons.lod");
    if (!icons) {
        return icons.error();
    }
    auto sprites = openArchive(vfs, "sprites.lod");
    if (!sprites) {
        return sprites.error();
    }
    auto games = openArchive(vfs, "games.lod");
    if (!games) {
        return games.error();
    }
    const auto dsft = dataFile(icons.value(), "dsft.bin");
    if (!dsft) {
        return dsft.error();
    }
    auto frames = data::SpriteFrameTable::parse(dsft.value());
    if (!frames) {
        return frames.error();
    }
    const auto dtft = dataFile(icons.value(), "dtft.bin");
    if (!dtft) {
        return dtft.error();
    }
    auto textureFrames = data::TextureFrameTable::parse(dtft.value());
    if (!textureFrames) {
        return textureFrames.error();
    }
    const auto ddeclist = dataFile(icons.value(), "ddeclist.bin");
    if (!ddeclist) {
        return ddeclist.error();
    }
    auto decorations = data::DecorationList::parse(ddeclist.value());
    if (!decorations) {
        return decorations.error();
    }
    const auto dmonlist = dataFile(icons.value(), "dmonlist.bin");
    if (!dmonlist) {
        return dmonlist.error();
    }
    auto monsters = data::MonsterList::parse(dmonlist.value());
    if (!monsters) {
        return monsters.error();
    }
    // The animated icons; a data directory without the table has none.
    data::IconFrameTable iconFrames;
    if (icons.value().find("dift.bin") != nullptr) {
        const auto dift = dataFile(icons.value(), "dift.bin");
        if (!dift) {
            return dift.error();
        }
        auto parsed = data::IconFrameTable::parse(dift.value());
        if (!parsed) {
            return parsed.error();
        }
        iconFrames = std::move(parsed).value();
    }
    // The object kinds; a data directory without the table has none.
    data::ObjectList objects;
    if (icons.value().find("dobjlist.bin") != nullptr) {
        const auto dobjlist = dataFile(icons.value(), "dobjlist.bin");
        if (!dobjlist) {
            return dobjlist.error();
        }
        auto parsed = data::ObjectList::parse(dobjlist.value());
        if (!parsed) {
            return parsed.error();
        }
        objects = std::move(parsed).value();
    }
    const auto dtile = dataFile(icons.value(), "dtile.bin");
    if (!dtile) {
        return dtile.error();
    }
    auto tiles = data::TileTable::parse(dtile.value());
    if (!tiles) {
        return tiles.error();
    }
    // A text table of icons.lod; an empty one when the data has none.
    const auto textTable = [&icons](std::string_view name) -> core::Result<data::TabTable> {
        if (icons.value().find(name) == nullptr) {
            return data::TabTable::parse({}, std::string(name));
        }
        const auto text = dataFile(icons.value(), std::string(name));
        if (!text) {
            return text.error();
        }
        return data::TabTable::parse(
            std::string_view(reinterpret_cast<const char*>(text.value().data()), text.value().size()),
            std::string(name));
    };
    // The names of the maps; a data directory without the table has none.
    const auto mapStats = textTable(kMapStats);
    if (!mapStats) {
        return mapStats.error();
    }
    const auto monsterTable = textTable(kMonsterTable);
    if (!monsterTable) {
        return monsterTable.error();
    }
    std::vector<data::VidArchive> videos;
    for (const char* name : {"anims/anims1.vid", "anims/anims2.vid"}) {
        if (!vfs.exists(name)) {
            continue;
        }
        const auto path = vfs.resolve(name);
        if (!path) {
            return path.error();
        }
        auto vid = data::VidArchive::open(path.value());
        if (!vid) {
            return vid.error();
        }
        videos.push_back(std::move(vid).value());
    }
    std::optional<data::LodArchive> addedIcons;
    if (vfs.exists("data/00 add.icons.lod")) {
        if (auto added = openArchive(vfs, "00 add.icons.lod")) {
            addedIcons = std::move(added).value();
        }
    }
    auto catalog =
        AssetCatalog(std::move(bitmaps).value(), std::move(icons).value(), std::move(sprites).value(),
                     std::move(games).value(), std::move(frames).value(),
                     Tables{.textureFrames = std::move(textureFrames).value(),
                            .iconFrames = std::move(iconFrames),
                            .decorations = std::move(decorations).value(),
                            .monsters = std::move(monsters).value(),
                            .objects = std::move(objects),
                            .tiles = std::move(tiles).value(),
                            .mapStats = data::MapStats::parse(mapStats.value()),
                            .monsterKinds = data::MonsterTable::parse(monsterTable.value())},
                     std::move(videos),
                     MadeImages(madeDir.empty() ? madeDir : madeDir / std::format("v{}", kMadeVersion)));
    catalog.m_addedIcons = std::move(addedIcons);
    return catalog;
}

std::span<const std::string> AssetCatalog::names(Kind kind) const {
    return m_names[static_cast<std::size_t>(kind)];
}

const data::LodArchive& AssetCatalog::archive(Kind kind) const {
    switch (kind) {
    case Kind::Texture:
        return m_bitmaps;
    case Kind::Icon:
        return m_icons;
    case Kind::Sprite:
        break;
    }
    return m_sprites;
}

Result<data::LodImage> AssetCatalog::image(Kind kind, std::string_view name) const {
    if (kind == Kind::Sprite) {
        return makeError("sprites are not LOD images", std::string(name));
    }
    const auto entry = archive(kind).data(name);
    if (!entry) {
        return entry.error();
    }
    return data::decodeLodImage(entry.value(), name);
}

std::uint64_t AssetCatalog::bytes(Kind kind, std::string_view name) const {
    const auto* entry = archive(kind).find(name);
    return entry != nullptr ? entry->size : 0;
}

std::uint64_t AssetCatalog::mapBytes(std::string_view file) const {
    const auto stem = file.substr(0, file.find('.'));
    std::uint64_t total = 0;
    for (const auto* extension : {".odm", ".ddm", ".blv", ".dlv"}) {
        if (const auto* entry = m_games.find(std::string(stem) + extension)) {
            total += entry->size;
        }
    }
    return total;
}

bool AssetCatalog::hasSprite(std::string_view name) const {
    return m_sprites.find(name) != nullptr;
}

Result<core::Image> AssetCatalog::sprite(std::string_view name, int paletteId) const {
    const auto entry = m_sprites.data(name);
    if (!entry) {
        return entry.error();
    }
    const auto sprite = data::decodeLodSprite(entry.value(), name);
    if (!sprite) {
        return sprite.error();
    }
    const auto palette = loadPalette(m_bitmaps, paletteId != 0 ? paletteId : sprite.value().paletteId);
    if (!palette) {
        return palette.error();
    }
    return data::toImage(sprite.value(), palette.value());
}

void AssetCatalog::setOwnImages(std::filesystem::path directory, const std::map<int, int>& streetKinds) {
    m_ownImages = std::move(directory);
    const auto image = [this](std::string_view name) {
        auto loaded = icon(name);
        return loaded ? std::move(loaded).value() : core::Image{};
    };
    m_residents = {image("resident_faces.png"),
                   image("resident_faces_extra.png"),
                   image("resident_fabrics.png"),
                   {},
                   {},
                   {}};
    m_architecture = {image("architecture.png"),
                      image("street.png"),
                      {},
                      image("quarry.png"),
                      bedrockTile(image("bedrock.png"))};
    std::ifstream street(m_ownImages.parent_path() / "street.json", std::ios::binary);
    if (street) {
        const auto manifest = nlohmann::json::parse(street, nullptr, false);
        for (const auto& [key, finish] :
             {std::pair{"door", StreetFinish::Door}, std::pair{"window", StreetFinish::Window},
              std::pair{"timber", StreetFinish::Timber}, std::pair{"masonry", StreetFinish::Masonry},
              std::pair{"roof", StreetFinish::Roof}, std::pair{"paving", StreetFinish::Paving},
              std::pair{"plaster", StreetFinish::Plaster}, std::pair{"beam", StreetFinish::Beam},
              std::pair{"eaves", StreetFinish::Eaves}, std::pair{"slate", StreetFinish::Slate},
              std::pair{"limestone", StreetFinish::Limestone}, std::pair{"gravel", StreetFinish::Gravel},
              std::pair{"verge", StreetFinish::Verge}}) {
            const auto names = manifest.find(key);
            if (names == manifest.end() || !names->is_array()) {
                continue;
            }
            for (const auto& name : *names) {
                if (name.is_string() && !name.get_ref<const std::string&>().empty()) {
                    auto texture = name.get<std::string>();
                    std::ranges::transform(texture, texture.begin(), lowerAscii);
                    m_architecture.finishes.emplace(std::move(texture), finish);
                }
            }
        }
    }
    // The optional art manifest names monster catalogue keys in order of
    // appearance variation. A missing family keeps its reconstructed mesh.
    std::ifstream input(m_ownImages.parent_path() / "models" / "creatures.json", std::ios::binary);
    if (input) {
        const auto manifest = nlohmann::json::parse(input, nullptr, false);
        const auto assign = [&](std::string_view key, Body body, Outfit outfit = Outfit::Resident) {
            const auto names = manifest.find(key);
            if (names == manifest.end() || !names->is_array())
                return;
            u32 variant = 0;
            for (const auto& name : *names) {
                const auto slot = variant++;
                if (!name.is_string())
                    continue;
                for (const auto& entry : monsters().entries()) {
                    if (!equalsIgnoringCase(entry.name, name.get_ref<const std::string&>()))
                        continue;
                    const auto group = frames().findGroup(entry.sprite(data::MonsterPose::Standing));
                    if (!group || !m_residents.groups.emplace(*group, body).second)
                        continue;
                    if (outfit == Outfit::Resident) {
                        m_residents.variants.emplace(*group, slot);
                    } else {
                        // Clothing follows the catalogue. Faces still follow the individual placement.
                        m_residents.costumes.emplace(*group, Costume{outfit, slot % 3});
                    }
                }
            }
        };
        for (const auto& creature : kCreatures)
            assign(creature.key, creature.body);
        assign("archer", Body::Human, Outfit::Archer);
        assign("barbarian", Body::Human, Outfit::Barbarian);
        assign("cleric", Body::Human, Outfit::Cleric);
        assign("druid", Body::Skirt, Outfit::Druid);
        assign("dwarf", Body::Human, Outfit::Dwarf);
        assign("chain", Body::Human, Outfit::Chain);
        assign("leather", Body::Human, Outfit::Leather);
        assign("guard", Body::Human, Outfit::Guard);
        assign("knight", Body::Human, Outfit::Knight);
        assign("merchant", Body::Human, Outfit::Merchant);
        assign("monk", Body::Human, Outfit::Monk);
        assign("noble", Body::Human, Outfit::Noble);
        assign("sorcerer", Body::Human, Outfit::Sorcerer);
        assign("thief", Body::Human, Outfit::Thief);
        assign("titan", Body::Human, Outfit::Titan);
        assign("worker", Body::Human, Outfit::Worker);
        assign("workerSkirt", Body::Skirt, Outfit::Worker);
    }
    for (const auto& [kind, sex] : streetKinds) {
        if (const auto* person = monsters().byId(static_cast<std::size_t>(kind))) {
            if (const auto group = frames().findGroup(person->sprite(data::MonsterPose::Standing)))
                m_residents.groups.emplace(*group, sex == 1 ? Body::Skirt : Body::Human);
        }
    }
}

bool AssetCatalog::setSculptedHeads(bool on) {
    m_residents.head = {};
    if (on) {
        std::ifstream input(m_ownImages.parent_path() / "models" / "resident_head.json", std::ios::binary);
        m_residents.head = HeadSculpt::read(input);
    }
    return m_residents.head.fitted();
}

Result<core::Image> AssetCatalog::icon(std::string_view name, bool keyIndex0) const {
    // Our own pictures (ui/images/<name>.png).
    constexpr std::string_view kPng = ".png";
    if (name.size() > kPng.size() && equalsIgnoringCase(name.substr(name.size() - kPng.size()), kPng)) {
        if (auto own = readPngFile(m_ownImages / std::string(name))) {
            return std::move(own).value();
        }
        return makeError("no picture of ours", std::string(name));
    }
    // The screens of the interface are PCX files (Makeme.pcx).
    constexpr std::string_view kPcx = ".pcx";
    if (name.size() > kPcx.size() && equalsIgnoringCase(name.substr(name.size() - kPcx.size()), kPcx)) {
        const auto bytes = dataFile(m_icons, std::string(name));
        if (!bytes) {
            return bytes.error();
        }
        return data::decodePcx(bytes.value(), name);
    }
    // The interface's sprites (the selection's frame, aframe1..6 of
    // sprites.lod, read from the exe), where icons.lod has none of the name.
    if (m_icons.find(name) == nullptr && hasSprite(name)) {
        return sprite(name, 0);
    }
    if (m_icons.find(name) == nullptr && m_addedIcons && m_addedIcons->find(name) != nullptr) {
        const auto entry = m_addedIcons->data(name);
        if (!entry) {
            return entry.error();
        }
        auto added = data::decodeLodImage(entry.value(), name);
        if (!added) {
            return added.error();
        }
        return data::toImage(added.value(), 0,
                             keyIndex0 ? data::ColorKey::Index0 : data::ColorKey::AsFlagged);
    }
    const auto lod = image(Kind::Icon, name);
    if (!lod) {
        return lod.error();
    }
    return data::toImage(lod.value(), 0, keyIndex0 ? data::ColorKey::Index0 : data::ColorKey::AsFlagged);
}

Result<std::vector<std::byte>> AssetCatalog::iconFile(std::string_view name) const {
    return dataFile(m_icons, std::string(name));
}

Result<data::Font> AssetCatalog::font(std::string_view name) const {
    const auto bytes = dataFile(m_icons, std::string(name));
    if (!bytes) {
        return bytes.error();
    }
    return data::Font::parse(bytes.value(), name);
}

Result<std::span<const std::byte>> AssetCatalog::video(std::string_view name) const {
    for (const auto& vid : m_videos) {
        if (const auto* entry = vid.find(name); entry != nullptr) {
            return vid.data(*entry);
        }
    }
    return core::makeError("no such video in anims/*.vid", std::string(name));
}

namespace {

std::vector<core::Image> originalLevels(const data::LodImage& lod, bool colorKey) {
    std::vector<core::Image> levels;
    levels.reserve(lod.levels.size());
    for (std::size_t level = 0; level < lod.levels.size(); ++level) {
        levels.push_back(
            data::toImage(lod, level, colorKey ? data::ColorKey::Index0 : data::ColorKey::AsFlagged));
    }
    return levels;
}

} // namespace

std::vector<core::Image> AssetCatalog::textureLevels(std::string_view name, bool colorKey) const {
    const auto lod = image(Kind::Texture, name);
    if (!lod) {
        return {};
    }
    return originalLevels(lod.value(), colorKey);
}

AssetCatalog::WorldTexture AssetCatalog::worldTexture(std::string_view name, bool colorKey) const {
    if (name.starts_with("#room-") || name == kFurnishingsTexture || name == "#waystation") {
        auto first = name == kFurnishingsTexture ? furnishingsAtlas(m_architecture)
                     : name == "#waystation"     ? waystationAtlas()
                                                 : roomTexture(name, m_architecture);
        if (first.empty())
            return {};
        WorldTexture local;
        local.size = IVec2(first.width(), first.height());
        local.levels.push_back(std::move(first));
        while (local.levels.back().width() > 1 || local.levels.back().height() > 1)
            local.levels.push_back(core::downsample(local.levels.back()));
        return local;
    }
    const auto* entry = m_bitmaps.find(name);
    if (!entry)
        return {};
    const auto decoded = data::decodeLodImage(m_bitmaps.data(*entry), name);
    if (!decoded || decoded.value().levels.empty()) {
        return {};
    }
    const auto& lod = decoded.value();
    WorldTexture result;
    result.size = IVec2(lod.width, lod.height);
    auto picture = m_artPacks.texture(name, lod.width, lod.height);
    if (!picture) {
        result.levels = originalLevels(lod, colorKey);
        result.original = !entry->patched;
        return result;
    }
    // Apply the same key as the original shore mask, including its palette
    // colour test. Keep any finer transparency painted by the artist.
    if (colorKey || (lod.flags & data::kLodImageColorKey) != 0) {
        const auto mask = data::toImage(lod, 0, data::ColorKey::Index0);
        const u32 scale = picture->width() / lod.width;
        for (u32 y = 0; y < picture->height(); ++y) {
            for (u32 x = 0; x < picture->width(); ++x) {
                if (mask.at(x / scale, y / scale).a == 0) {
                    picture->at(x, y).a = 0;
                }
            }
        }
    }
    result.levels.push_back(std::move(*picture));
    return result;
}

Result<AssetCatalog::OutdoorMap> AssetCatalog::outdoorMap(std::string_view name) const {
    return data::loadOutdoorMap(m_games, name);
}

Result<AssetCatalog::IndoorMap> AssetCatalog::indoorMap(std::string_view name) const {
    return data::loadIndoorMap(m_games, name);
}

} // namespace mm6r::assets
