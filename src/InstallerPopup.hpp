#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

// One .geode package found in the GitHub repository, with the metadata read
// from the mod.json inside the package itself (never from the file name).
struct CatalogEntry {
    std::string fileName;      // e.g. "omkusii.example.geode"
    std::string downloadUrl;   // raw download URL from the GitHub API
    uint64_t fileSize = 0;

    // Filled in from the package's mod.json:
    std::string id;
    std::string name;
    std::string version;
    std::string description;
    std::string developer;

    // Empty when the package can be installed on this device; otherwise a
    // short human-readable reason shown on the card.
    std::string problem;

    bool metadataLoaded = false;
    bool installedNow = false;  // installed during this popup session

    // Package bytes kept from the metadata download so DOWNLOAD does not
    // have to fetch the same file twice. Dropped for very large packages,
    // which are downloaded again on install instead.
    std::shared_ptr<geode::ByteVector> cachedPackage;

    // logo.png extracted from the package, shown on the catalog row.
    std::shared_ptr<geode::ByteVector> logoData;
};

class InstallerPopup : public geode::Popup {
protected:
    bool init() override;

    void fetchCatalog();
    void fetchNextMetadata();
    void rebuildList();
    void setStatus(std::string const& text);
    void installEntry(size_t index);
    void finishInstall(size_t index, geode::ByteVector const& package);
    void onRestart();

    geode::ScrollLayer* m_scroll = nullptr;
    cocos2d::CCLabelBMFont* m_statusLabel = nullptr;
    CCMenuItemSpriteExtra* m_restartButton = nullptr;
    CCMenuItemSpriteExtra* m_refreshButton = nullptr;

    std::vector<CatalogEntry> m_entries;
    size_t m_nextMetadata = 0;
    bool m_busy = false;
    bool m_installedSomething = false;

    // One holder per in-flight request. The holders live as long as the
    // popup, so closing the popup cancels its requests and callbacks can
    // safely capture `this`.
    std::vector<std::unique_ptr<geode::async::TaskHolder<geode::utils::web::WebResponse>>> m_holders;

    template <class Future, class Callback>
    void spawnRequest(Future&& future, Callback&& callback) {
        auto holder = std::make_unique<geode::async::TaskHolder<geode::utils::web::WebResponse>>();
        holder->spawn(std::forward<Future>(future), std::forward<Callback>(callback));
        m_holders.push_back(std::move(holder));
    }

public:
    static InstallerPopup* create();
};
