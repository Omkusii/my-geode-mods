#include "InstallerPopup.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>

using namespace geode::prelude;

namespace {

constexpr char const* kCatalogUrl =
    "https://api.github.com/repos/Omkusii/my-geode-mods/contents/";
constexpr uint64_t kMaxPackageSize = 64ull * 1024 * 1024;
constexpr uint64_t kMaxCachedSize = 32ull * 1024 * 1024;

std::string toLower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

bool endsWith(std::string const& value, std::string const& suffix) {
    return value.size() >= suffix.size() &&
        value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// GD bitmap fonts only cover plain ASCII, so anything else (newlines,
// Cyrillic, emoji in a description...) becomes a space instead of a
// broken glyph.
std::string sanitize(std::string const& text, size_t maxLength) {
    std::string out;
    out.reserve(std::min(text.size(), maxLength));
    for (unsigned char c : text) {
        if (out.size() >= maxLength) break;
        out.push_back(c >= 0x20 && c < 0x7f ? static_cast<char>(c) : ' ');
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::optional<std::string> jsonString(matjson::Value const& object, char const* key) {
    if (!object.isObject() || !object.contains(key)) return std::nullopt;
    auto value = object[key].asString();
    if (!value) return std::nullopt;
    return value.unwrap();
}

bool isValidModID(std::string const& id) {
    // Same shape Geode itself accepts: "developer.mod-name".
    if (id.find('.') == std::string::npos) return false;
    for (unsigned char c : id) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '.' || c == '-' || c == '_';
        if (!ok) return false;
    }
    return !id.starts_with('.') && !id.ends_with('.');
}

// Reads mod.json out of a .geode package held in memory and checks that the
// package can actually run here: valid metadata, supported Geode version,
// matching GD version and an Android 64-bit binary inside.
// Fills entry's metadata fields; returns "" when installable, otherwise a
// short reason to show on the card.
std::string inspectPackage(ByteVector const& package, CatalogEntry& entry) {
    auto unzipRes = file::Unzip::create(ByteSpan(package));
    if (!unzipRes) return "Damaged .geode package";
    auto unzip = std::move(unzipRes.unwrap());

    if (!unzip.hasEntry("mod.json")) return "No mod.json inside package";
    auto modJsonDataRes = unzip.extract("mod.json");
    if (!modJsonDataRes) return "Cannot read mod.json";
    auto modJsonData = std::move(modJsonDataRes.unwrap());

    auto modJsonRes = matjson::parse(std::string(modJsonData.begin(), modJsonData.end()));
    if (!modJsonRes) return "Broken mod.json";
    auto modJson = std::move(modJsonRes.unwrap());
    if (!modJson.isObject()) return "Broken mod.json";

    auto id = jsonString(modJson, "id");
    auto name = jsonString(modJson, "name");
    auto version = jsonString(modJson, "version");
    if (!id || !isValidModID(*id)) return "Bad mod id in mod.json";
    if (!name || name->empty()) return "No name in mod.json";
    if (!version || !VersionInfo::parse(*version)) return "Bad version in mod.json";

    entry.id = *id;
    entry.name = sanitize(*name, 40);
    entry.version = *version;
    entry.description = sanitize(jsonString(modJson, "description").value_or(""), 90);

    if (auto developer = jsonString(modJson, "developer")) {
        entry.developer = sanitize(*developer, 32);
    } else if (modJson.contains("developers") && modJson["developers"].isArray()) {
        std::string joined;
        for (auto const& dev : modJson["developers"].asArray().unwrap()) {
            if (auto devName = dev.asString()) {
                if (!joined.empty()) joined += ", ";
                joined += devName.unwrap();
            }
        }
        entry.developer = sanitize(joined, 32);
    }

    auto geodeVersionStr = jsonString(modJson, "geode");
    if (!geodeVersionStr) return "No Geode version in mod.json";
    auto geodeVersion = VersionInfo::parse(*geodeVersionStr);
    if (!geodeVersion) return "Bad Geode version in mod.json";
    if (!Loader::get()->isModVersionSupported(geodeVersion.unwrap())) {
        return fmt::format(
            "Made for Geode {}, you have {}",
            *geodeVersionStr, Loader::get()->getVersion().toNonVString()
        );
    }

    std::optional<std::string> gdAndroid;
    if (modJson.contains("gd") && modJson["gd"].isObject()) {
        gdAndroid = jsonString(modJson["gd"], "android");
    }
    if (!gdAndroid) return "No Android GD version in mod.json";
    auto gameVersion = Loader::get()->getGameVersion();
    if (*gdAndroid != "*" && *gdAndroid != gameVersion) {
        return fmt::format("Made for GD {}, you have {}", *gdAndroid, gameVersion);
    }

    if (unzip.hasEntry("logo.png")) {
        if (auto logoRes = unzip.extract("logo.png")) {
            auto logo = std::move(logoRes.unwrap());
            if (!logo.empty() && logo.size() <= 2 * 1024 * 1024) {
                entry.logoData = std::make_shared<ByteVector>(std::move(logo));
            }
        }
    }

    if (!unzip.hasEntry(entry.id + ".android64.so")) {
        if (unzip.hasEntry(entry.id + ".android32.so")) {
            return "Only 32-bit Android binary inside";
        }
        return "No Android 64-bit binary inside";
    }

    return "";
}

std::optional<VersionInfo> installedVersion(std::string const& id) {
    if (auto* mod = Loader::get()->getInstalledMod(id)) {
        return mod->getVersion();
    }
    return std::nullopt;
}

// Finds the .geode file in the mods folder that already holds this mod id,
// whatever its file name is, so an update replaces it instead of leaving
// two packages with the same id side by side.
std::optional<std::filesystem::path> findExistingPackage(std::string const& id) {
    std::error_code ec;
    auto modsDir = std::filesystem::path(dirs::getModsDir().string());
    for (auto const& item : std::filesystem::directory_iterator(modsDir, ec)) {
        if (ec) break;
        auto path = item.path();
        if (!item.is_regular_file(ec)) continue;
        if (!endsWith(toLower(path.filename().string()), ".geode")) continue;

        auto unzipRes = file::Unzip::create(asp::fs::Path{path.string()});
        if (!unzipRes) continue;
        auto unzip = std::move(unzipRes.unwrap());
        if (!unzip.hasEntry("mod.json")) continue;
        auto dataRes = unzip.extract("mod.json");
        if (!dataRes) continue;
        auto data = std::move(dataRes.unwrap());
        auto jsonRes = matjson::parse(std::string(data.begin(), data.end()));
        if (!jsonRes) continue;
        if (jsonString(jsonRes.unwrap(), "id").value_or("") == id) {
            return path;
        }
    }
    return std::nullopt;
}

// Writes the package into the Geode mods folder safely: verify first, write
// to a temporary name, verify what landed on disk, keep a .bak of the file
// being replaced, then rename into place. Returns an error message, or ""
// on success.
std::string installPackage(CatalogEntry const& entry, ByteVector const& package) {
    CatalogEntry check = entry;
    if (auto problem = inspectPackage(package, check); !problem.empty()) {
        return problem;
    }
    if (check.id != entry.id) {
        return "Package id changed since the catalog loaded";
    }

    auto modsDir = std::filesystem::path(dirs::getModsDir().string());
    if (auto res = file::createDirectoryAll(dirs::getModsDir()); !res) {
        return fmt::format("Cannot create mods folder: {}", res.unwrapErr());
    }

    auto target = findExistingPackage(entry.id)
        .value_or(modsDir / (entry.id + ".geode"));

    // Never overwrite a file that is not this mod (someone else's package
    // that happens to sit at the canonical name, or a damaged file).
    std::error_code ec;
    if (std::filesystem::exists(target, ec)) {
        auto existing = findExistingPackage(entry.id);
        if (!existing || *existing != target) {
            return fmt::format(
                "{} already exists and is not this mod, not overwriting it",
                target.filename().string()
            );
        }
    }

    auto tempPath = modsDir / (".omkusii-install-" + entry.id + ".tmp");
    if (auto res = file::writeBinarySafe(asp::fs::Path{tempPath.string()}, ByteSpan(package)); !res) {
        return fmt::format("Cannot write package: {}", res.unwrapErr());
    }

    // Verify the bytes that actually landed on disk before replacing anything.
    {
        auto unzipRes = file::Unzip::create(asp::fs::Path{tempPath.string()});
        bool ok = false;
        if (unzipRes) {
            auto unzip = std::move(unzipRes.unwrap());
            if (unzip.hasEntry("mod.json")) {
                if (auto dataRes = unzip.extract("mod.json")) {
                    auto data = std::move(dataRes.unwrap());
                    if (auto jsonRes = matjson::parse(std::string(data.begin(), data.end()))) {
                        ok = jsonString(jsonRes.unwrap(), "id").value_or("") == entry.id;
                    }
                }
            }
        }
        if (!ok) {
            std::filesystem::remove(tempPath, ec);
            return "Written package failed verification, nothing changed";
        }
    }

    std::filesystem::path backup;
    if (std::filesystem::exists(target, ec)) {
        backup = target;
        backup += ".bak";
        std::filesystem::remove(backup, ec);
        std::filesystem::rename(target, backup, ec);
        if (ec) {
            std::filesystem::remove(tempPath, ec);
            return fmt::format("Cannot back up current package: {}", ec.message());
        }
    }

    std::filesystem::rename(tempPath, target, ec);
    if (ec) {
        std::error_code restoreEc;
        if (!backup.empty()) std::filesystem::rename(backup, target, restoreEc);
        std::filesystem::remove(tempPath, restoreEc);
        return fmt::format("Cannot move package into place: {}", ec.message());
    }

    log::info("[Omkusii Mod Installer] installed {} {} -> {}",
        entry.id, entry.version, target.filename().string());
    return "";
}

web::WebRequest makeRequest() {
    auto req = web::WebRequest();
    req.userAgent("Omkusii-Mod-Installer");
    req.header("Accept", "application/vnd.github+json");
    req.header("X-GitHub-Api-Version", "2022-11-28");
    req.timeout(asp::Duration::fromSecs(60));
    return req;
}

std::string httpProblem(web::WebResponse const& res) {
    if (res.code() == 403 || res.code() == 429) {
        return "GitHub rate limit hit, try again in a bit";
    }
    if (res.code() == 404) return "Not found on GitHub (404)";
    if (res.code() == 0) return "No internet connection";
    return fmt::format("GitHub answered HTTP {}", res.code());
}

CCLabelBMFont* makeLabel(std::string const& text, char const* font, float scale,
                         ccColor3B color = {255, 255, 255}) {
    auto label = CCLabelBMFont::create(text.c_str(), font);
    label->setScale(scale);
    label->setColor(color);
    label->setAnchorPoint({0.f, 0.5f});
    return label;
}


// Builds a sprite from a mod's logo.png bytes, or nullptr when the package
// has no usable logo.
CCSprite* makeLogoSprite(CatalogEntry const& entry) {
    if (!entry.logoData || entry.logoData->empty()) return nullptr;
    auto image = new CCImage();
    bool ok = image->initWithImageData(
        entry.logoData->data(), entry.logoData->size(), CCImage::kFmtPng);
    if (!ok) {
        delete image;
        return nullptr;
    }
    auto texture = new CCTexture2D();
    ok = texture->initWithImage(image);
    image->release();
    if (!ok) {
        delete texture;
        return nullptr;
    }
    texture->autorelease();
    auto sprite = CCSprite::createWithTexture(texture);
    if (!sprite) return nullptr;
    auto size = sprite->getContentSize();
    float scale = 40.f / std::max(size.width, size.height);
    sprite->setScale(scale);
    return sprite;
}

} // namespace

InstallerPopup* InstallerPopup::create() {
    auto ret = new InstallerPopup();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool InstallerPopup::init() {
    if (!Popup::init(460.f, 300.f)) return false;
    this->setID("installer-popup"_spr);

    // Jade-style panel: dark body, teal frame, title inside the top bar.
    if (m_bgSprite) m_bgSprite->setVisible(false);
    auto panel = CCSprite::create("panel-bg.png"_spr);
    panel->setPosition({230.f, 150.f});
    m_mainLayer->addChild(panel, -1);

    auto title = makeLabel("OMKUSII MOD INSTALLER", "bigFont.fnt", 0.52f);
    title->setAnchorPoint({0.5f, 0.5f});
    title->setPosition({230.f, 278.f});
    m_mainLayer->addChild(title);

    // Inner body of the panel texture: x 25..435, y 44..256.
    m_scroll = ScrollLayer::create({406.f, 208.f});
    m_scroll->setPosition({27.f, 46.f});
    m_mainLayer->addChild(m_scroll);

    m_statusLabel = makeLabel("Loading catalog from GitHub...", "chatFont.fnt", 0.55f,
                              {210, 245, 225});
    m_statusLabel->setAnchorPoint({0.5f, 0.5f});
    m_statusLabel->setPosition({230.f, 22.f});
    m_mainLayer->addChild(m_statusLabel);

    auto menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(menu);

    auto refreshSprite = ButtonSprite::create("REFRESH");
    refreshSprite->setScale(0.42f);
    m_refreshButton = CCMenuItemExt::createSpriteExtra(
        refreshSprite, [this](CCMenuItemSpriteExtra*) { this->fetchCatalog(); });
    m_refreshButton->setID("refresh-button"_spr);
    m_refreshButton->setPosition({412.f, 278.f});
    menu->addChild(m_refreshButton);

    auto restartSprite = ButtonSprite::create("RESTART");
    restartSprite->setScale(0.55f);
    m_restartButton = CCMenuItemExt::createSpriteExtra(
        restartSprite, [this](CCMenuItemSpriteExtra*) { this->onRestart(); });
    m_restartButton->setID("restart-button"_spr);
    m_restartButton->setPosition({412.f, 22.f});
    m_restartButton->setVisible(false);
    menu->addChild(m_restartButton);

    this->fetchCatalog();
    return true;
}

void InstallerPopup::setStatus(std::string const& text) {
    if (m_statusLabel) m_statusLabel->setString(sanitize(text, 72).c_str());
}

void InstallerPopup::fetchCatalog() {
    if (m_busy) return;
    m_busy = true;
    m_entries.clear();
    m_nextMetadata = 0;
    this->rebuildList();
    this->setStatus("Loading catalog from GitHub...");

    auto req = makeRequest();
    this->spawnRequest(req.get(kCatalogUrl), [this](web::WebResponse res) {
        m_busy = false;
        if (!res.ok()) {
            this->setStatus(httpProblem(res));
            return;
        }
        auto jsonRes = res.json();
        if (!jsonRes || !jsonRes.unwrap().isArray()) {
            this->setStatus("GitHub sent something unexpected");
            return;
        }

        size_t ignored = 0;
        for (auto const& item : jsonRes.unwrap().asArray().unwrap()) {
            auto type = jsonString(item, "type").value_or("");
            auto name = jsonString(item, "name").value_or("");
            // LICENSE, sources, archives, folders: only .geode files in the
            // repository root are installable candidates.
            if (type != "file" || !endsWith(toLower(name), ".geode")) {
                ++ignored;
                continue;
            }
            CatalogEntry entry;
            entry.fileName = name;
            entry.downloadUrl = jsonString(item, "download_url").value_or("");
            if (auto size = item["size"].asInt()) {
                entry.fileSize = static_cast<uint64_t>(std::max<int64_t>(size.unwrap(), 0));
            }
            if (entry.downloadUrl.empty()) {
                entry.problem = "GitHub gave no download link";
                entry.metadataLoaded = true;
            } else if (entry.fileSize > kMaxPackageSize) {
                entry.problem = "Package is too large";
                entry.metadataLoaded = true;
            }
            m_entries.push_back(std::move(entry));
        }

        log::info("[Omkusii Mod Installer] catalog: {} .geode file(s), {} ignored",
            m_entries.size(), ignored);

        if (m_entries.empty()) {
            this->setStatus("No .geode mods in the repository yet");
            this->rebuildList();
            return;
        }
        this->fetchNextMetadata();
    });
}

void InstallerPopup::fetchNextMetadata() {
    while (m_nextMetadata < m_entries.size() &&
           m_entries[m_nextMetadata].metadataLoaded) {
        ++m_nextMetadata;
    }
    if (m_nextMetadata >= m_entries.size()) {
        m_busy = false;
        this->setStatus(fmt::format(
            "{} mod(s) from github.com/Omkusii/my-geode-mods", m_entries.size()));
        this->rebuildList();
        return;
    }

    m_busy = true;
    size_t index = m_nextMetadata;
    this->setStatus(fmt::format("Reading mod.json {}/{}...",
        index + 1, m_entries.size()));

    auto req = makeRequest();
    this->spawnRequest(req.get(m_entries[index].downloadUrl),
                       [this, index](web::WebResponse res) {
        auto& entry = m_entries[index];
        entry.metadataLoaded = true;
        if (!res.ok()) {
            entry.problem = httpProblem(res);
        } else {
            auto package = std::make_shared<ByteVector>(res.data());
            if (package->empty() || package->size() > kMaxPackageSize) {
                entry.problem = "Downloaded package has a bad size";
            } else {
                entry.problem = inspectPackage(*package, entry);
                if (package->size() <= kMaxCachedSize) {
                    entry.cachedPackage = std::move(package);
                }
            }
        }
        ++m_nextMetadata;
        this->rebuildList();
        this->fetchNextMetadata();
    });
}

void InstallerPopup::rebuildList() {
    if (!m_scroll) return;
    auto content = m_scroll->m_contentLayer;
    content->removeAllChildren();

    constexpr float kRowW = 406.f;
    constexpr float kRowH = 52.f;
    constexpr float kGap = 2.f;
    float totalH = std::max(208.f,
        static_cast<float>(m_entries.size()) * (kRowH + kGap));
    content->setContentSize({kRowW, totalH});

    for (size_t i = 0; i < m_entries.size(); ++i) {
        auto const& entry = m_entries[i];
        auto card = CCNode::create();
        card->setContentSize({kRowW, kRowH});
        card->setAnchorPoint({0.f, 0.f});
        card->setPosition({0.f, totalH - (static_cast<float>(i) + 1.f) * (kRowH + kGap)});

        // Alternating dark row + separator line, Jade-style.
        auto bg = CCLayerColor::create(
            i % 2 == 0 ? ccc4(255, 255, 255, 10) : ccc4(0, 0, 0, 36),
            kRowW, kRowH);
        card->addChild(bg);
        auto line = CCLayerColor::create({0, 0, 0, 90}, kRowW, 1.f);
        card->addChild(line);

        // Mod logo from inside the package (fallback: our plane button).
        if (auto logo = makeLogoSprite(entry)) {
            logo->setPosition({28.f, kRowH / 2.f});
            card->addChild(logo);
        } else {
            auto fallback = CCSprite::create("installer-button.png"_spr);
            fallback->setScale(1.25f);
            fallback->setPosition({28.f, kRowH / 2.f});
            card->addChild(fallback);
        }

        std::string title = entry.metadataLoaded && !entry.name.empty()
            ? entry.name
            : entry.fileName;
        auto titleLabel = makeLabel(title, "bigFont.fnt", 0.44f);
        titleLabel->limitLabelWidth(270.f, 0.44f, 0.2f);
        titleLabel->setPosition({58.f, 36.f});
        card->addChild(titleLabel);

        std::string sub;
        ccColor3B subColor = {165, 205, 180};
        if (!entry.metadataLoaded) {
            sub = "Reading mod.json...";
        } else if (!entry.problem.empty()) {
            sub = entry.problem;
            subColor = {255, 190, 120};
        } else {
            sub = entry.version;
            if (!entry.description.empty()) sub += "  " + entry.description;
            else if (!entry.developer.empty()) sub += "  by " + entry.developer;
        }
        auto subLabel = makeLabel(sub, "chatFont.fnt", 0.58f, subColor);
        subLabel->limitLabelWidth(272.f, 0.58f, 0.3f);
        subLabel->setPosition({58.f, 15.f});
        card->addChild(subLabel);

        // Round action button, Jade-style: green arrow = download,
        // orange arrow = update, gear = installed, X = blocked.
        char const* icon = "icon-download.png";
        bool enabled = entry.metadataLoaded && entry.problem.empty();
        if (!entry.metadataLoaded) {
            icon = "icon-loading.png";
            enabled = false;
        } else if (!entry.problem.empty()) {
            icon = "icon-blocked.png";
            enabled = false;
        } else if (entry.installedNow) {
            icon = "icon-installed.png";
            enabled = false;
        } else if (auto current = installedVersion(entry.id)) {
            auto catalog = VersionInfo::parse(entry.version);
            if (catalog && catalog.unwrap() > *current) {
                icon = "icon-update.png";
            } else {
                icon = "icon-installed.png";
                enabled = false;
            }
        }

        auto buttonSprite = CCSprite::create(fmt::format("{}"_spr, icon).c_str());
        buttonSprite->setScale(0.58f);
        auto button = CCMenuItemExt::createSpriteExtra(
            buttonSprite, [this, i](CCMenuItemSpriteExtra*) { this->installEntry(i); });
        button->setID(fmt::format("download-button-{}", i));
        button->setEnabled(enabled);

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        button->setPosition({kRowW - 30.f, kRowH / 2.f});
        menu->addChild(button);
        card->addChild(menu);

        content->addChild(card);
    }

    m_scroll->scrollToTop();
}

void InstallerPopup::installEntry(size_t index) {
    if (index >= m_entries.size() || m_busy) return;
    auto& entry = m_entries[index];
    if (!entry.problem.empty() || entry.installedNow) return;

    if (entry.cachedPackage) {
        this->finishInstall(index, *entry.cachedPackage);
        return;
    }

    m_busy = true;
    this->setStatus(fmt::format("Downloading {}...", entry.name));
    auto req = makeRequest();
    this->spawnRequest(req.get(entry.downloadUrl),
                       [this, index](web::WebResponse res) {
        m_busy = false;
        if (!res.ok()) {
            this->setStatus(httpProblem(res));
            return;
        }
        this->finishInstall(index, res.data());
    });
}

void InstallerPopup::finishInstall(size_t index, ByteVector const& package) {
    auto& entry = m_entries[index];
    if (auto error = installPackage(entry, package); !error.empty()) {
        log::warn("[Omkusii Mod Installer] install of {} failed: {}", entry.id, error);
        this->setStatus(error);
        FLAlertLayer::create("Install failed", error, "OK")->show();
        return;
    }

    entry.installedNow = true;
    entry.cachedPackage.reset();
    m_installedSomething = true;
    if (m_restartButton) m_restartButton->setVisible(true);
    this->setStatus(fmt::format("{} {} installed. Restart to load it.",
        entry.name, entry.version));
    Notification::create(
        fmt::format("{} installed", entry.name), NotificationIcon::Success)->show();
    this->rebuildList();
}

void InstallerPopup::onRestart() {
    if (!m_installedSomething) return;
    createQuickPopup(
        "Restart Geometry Dash?",
        "The installed mod(s) will load after the restart. "
        "If the game does not restart by itself, close it and open it again manually.",
        "Later", "Restart",
        [](FLAlertLayer*, bool restart) {
            if (restart) {
                utils::game::restart(true);
            }
        }
    );
}
