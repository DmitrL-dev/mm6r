#include "mm6r/assets/art_pack.h"

#include "mm6r/assets/made_images.h"
#include "mm6r/core/log.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>
#include <numbers>
#include <system_error>

namespace mm6r::assets {

using core::makeError;
using core::Result;
namespace fs = std::filesystem;

namespace {

constexpr std::string_view kDecoration = "decor/";
constexpr std::string_view kSprite = "sprite/";
constexpr std::string_view kTexture = "tex/";

std::string lowered(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](char c) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    });
    return out;
}

// Manifests can travel between platforms. Treat both separators the same
// way and reject drive names even when reading a pack on Unix.
std::optional<fs::path> relativeFile(std::string name) {
    std::ranges::replace(name, '\\', '/');
    if (name.empty() || name.front() == '/' || name.find(':') != std::string::npos ||
        name.find('\0') != std::string::npos) {
        return std::nullopt;
    }
    fs::path path(name);
    if (!path.has_filename() || std::ranges::find(path, "..") != path.end()) {
        return std::nullopt;
    }
    return path.lexically_normal();
}

// A manifest can describe files still to be installed. Reject paths that
// pass through links, and devices or pipes that could block a read.
bool safePath(const fs::path& root, const fs::path& file) {
    fs::path current = root;
    std::error_code error;
    fs::file_status status;
    for (const auto& part : file.lexically_relative(root)) {
        current /= part;
        status = fs::symlink_status(current, error);
        if (status.type() == fs::file_type::not_found) {
            return true;
        }
        if (error || fs::is_symlink(status)) {
            return false;
        }
    }
    return fs::is_regular_file(status);
}

std::optional<core::Image> picture(const fs::path& file) {
    if (lowered(file.extension().string()) == ".png") {
        if (auto image = readPngFile(file)) {
            return image;
        }
    }
    core::logger("assets")->warn("art pack: cannot read PNG {}", file.string());
    return std::nullopt;
}

} // namespace

Result<ArtPack> ArtPack::open(const std::filesystem::path& directory) {
    const auto manifest = directory / "manifest.json";
    std::error_code error;
    const auto status = fs::symlink_status(manifest, error);
    if (status.type() == fs::file_type::not_found) {
        return ArtPack{};
    }
    if (!fs::is_regular_file(status)) {
        return makeError("expected a regular file", manifest.string());
    }
    std::ifstream in(manifest, std::ios::binary);
    if (!in) {
        return makeError("cannot open manifest", manifest.string());
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto parsed = parse(text, directory);
    if (!parsed) {
        return parsed;
    }
    const auto unsafe = [&](const fs::path& file) {
        if (safePath(directory, file)) {
            return false;
        }
        core::logger("assets")->warn("art pack: unsafe path {}", file.string());
        return true;
    };
    auto& pack = parsed.value();
    std::erase_if(pack.m_sprites, [&](const auto& entry) { return unsafe(entry.second); });
    std::erase_if(pack.m_textures, [&](const auto& entry) { return unsafe(entry.second); });
    std::erase_if(pack.m_decorations, [&](const auto& entry) { return unsafe(entry.second.file); });
    return parsed;
}

Result<ArtPack> ArtPack::parse(std::string_view manifest, const std::filesystem::path& directory) {
    const auto where = (directory / "manifest.json").string();
    const auto root = nlohmann::json::parse(manifest, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", where);
    }
    ArtPack pack;
    try {
        const auto entries = root.find("entries");
        if (entries == root.end()) {
            return pack;
        }
        if (!entries->is_object()) {
            return makeError("expected an entries object", where);
        }
        for (const auto& [key, entry] : entries->items()) {
            const auto name = lowered(key);
            const auto prefix = name.substr(0, name.find('/') + 1);
            if ((prefix != kSprite && prefix != kDecoration && prefix != kTexture) || name == prefix) {
                continue;
            }
            const auto field = prefix == kTexture ? "albedo" : (prefix == kSprite ? "picture" : "model");
            if (!entry.contains(field)) {
                continue;
            }
            const auto path = relativeFile(entry.at(field).get<std::string>());
            if (!path) {
                return makeError("invalid relative path for " + key, where);
            }
            const auto id = name.substr(prefix.size());
            if (prefix == kTexture) {
                pack.m_textures.insert_or_assign(id, directory / *path);
                continue;
            }
            if (prefix == kSprite) {
                pack.m_sprites.insert_or_assign(id, directory / *path);
                continue;
            }
            ArtModel model{.file = directory / *path};
            constexpr float kDegree = std::numbers::pi_v<float> / 180.0f;
            model.yaw = entry.value("yaw", 0.0f) * kDegree;
            if (entry.contains("height")) {
                model.height = entry.at("height").get<float>();
            }
            if (!std::isfinite(model.yaw) ||
                (model.height && (!std::isfinite(*model.height) || *model.height <= 0.0f))) {
                return makeError("invalid yaw or height for " + key, where);
            }
            pack.m_decorations.insert_or_assign(id, std::move(model));
        }
    } catch (const nlohmann::json::exception& error) {
        return makeError(error.what(), where);
    }
    return pack;
}

const ArtModel* ArtPack::decoration(std::string_view name) const {
    const auto found = m_decorations.find(lowered(name));
    return found != m_decorations.end() ? &found->second : nullptr;
}

const std::filesystem::path* ArtPack::sprite(std::string_view name) const {
    const auto found = m_sprites.find(lowered(name));
    return found != m_sprites.end() ? &found->second : nullptr;
}

const fs::path* ArtPack::texture(std::string_view name) const {
    const auto found = m_textures.find(lowered(name));
    return found != m_textures.end() ? &found->second : nullptr;
}

Resolver Resolver::open(const fs::path& root) {
    Resolver resolver;
    const auto add = [&](const fs::path& directory) {
        auto pack = ArtPack::open(directory);
        if (!pack) {
            core::logger("assets")->warn("art pack: {}: {}", pack.error().message, pack.error().context);
        } else if (!pack.value().empty()) {
            resolver.m_packs.push_back(std::move(pack).value());
        }
    };
    add(root);
    const auto packs = root / "packs";
    std::error_code error;
    if (fs::is_directory(fs::symlink_status(packs, error))) {
        std::vector<fs::path> directories;
        for (fs::directory_iterator it(packs, error), end; !error && it != end; it.increment(error)) {
            std::error_code statError;
            if (fs::is_directory(it->symlink_status(statError))) {
                directories.push_back(it->path());
            }
        }
        if (error) {
            core::logger("assets")->warn("art pack: {}: {}", packs.string(), error.message());
        }
        std::ranges::sort(directories);
        for (const auto& directory : directories) {
            add(directory);
        }
    }
    std::ranges::reverse(resolver.m_packs);
    return resolver;
}

std::optional<core::Image> Resolver::sprite(std::string_view name) const {
    for (const auto& pack : m_packs) {
        if (const auto* file = pack.sprite(name)) {
            if (auto image = picture(*file)) {
                return image;
            }
        }
    }
    return std::nullopt;
}

std::optional<core::Image> Resolver::texture(std::string_view name, u32 width, u32 height) const {
    if (width == 0 || height == 0) {
        return std::nullopt;
    }
    for (const auto& pack : m_packs) {
        const auto* file = pack.texture(name);
        if (!file) {
            continue;
        }
        auto image = picture(*file);
        if (!image) {
            continue;
        }
        if (image->width() % width == 0 && image->height() % height == 0 &&
            image->width() / width == image->height() / height) {
            return image;
        }
        core::logger("assets")->warn("art pack: {} is {}x{}, expected a multiple of {}x{}", file->string(),
                                     image->width(), image->height(), width, height);
    }
    return std::nullopt;
}

const ArtModel* Resolver::decoration(std::string_view name,
                                     const std::function<bool(const fs::path&)>& usable) const {
    for (const auto& pack : m_packs) {
        const auto* model = pack.decoration(name);
        if (model && usable(model->file)) {
            return model;
        }
    }
    return nullptr;
}

} // namespace mm6r::assets
