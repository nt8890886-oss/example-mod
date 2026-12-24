#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <deque>

using namespace geode::prelude;

static std::deque<Ref<CheckpointObject>> g_history;
static bool g_input[2] = {false, false};  // nut dang giu trong game
static bool g_pending = false;            // sap chet, can lui
static bool g_rewinding = false;
static int g_dead = 0;                    // nguoi choi nao sap chet
static int g_fails = 0;                   // so lan ket lien tiep
static int g_safe = 0;                    // so buoc song sot

static bool active() {
    auto pl = PlayLayer::get();
    return pl && pl->m_isPracticeMode && Mod::get()->getSettingValue<bool>("enabled");
}

class $modify(GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        if (button == 1) g_input[isPlayer1 ? 0 : 1] = down;
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        if (!active() || g_pending || g_rewinding) return;
        auto pl = PlayLayer::get();
        auto p = pl->m_player1;
        if (!p || !p->m_isDart) return;

        if (++g_safe > 24) g_fails = 0;
        if (auto cp = pl->createCheckpoint()) {
            g_history.emplace_back(cp);
            if (g_history.size() > 60) g_history.pop_front();
        }
    }
};

class $modify(PlayLayer) {
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (active() && object != m_anticheatSpike && player &&
            player->m_isDart && !g_history.empty()) {
            // chan cai chet, lui lai sau khi het khung hinh
            if (!g_pending) g_dead = player == m_player2 ? 1 : 0;
            g_pending = true;
            return;
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (!g_pending) return;
        g_pending = false;
        if (g_history.empty()) return;

        // ket cang lau thi lui cang xa
        int back = Mod::get()->getSettingValue<int64_t>("backstep") + g_fails / 2;
        ++g_fails;
        g_safe = 0;
        while (back-- > 1 && g_history.size() > 1) g_history.pop_back();
        Ref<CheckpointObject> cp = g_history.back();

        // doi trang thai nut: dang tha thi giu, dang giu thi tha
        bool p1 = g_input[0];
        bool p2 = g_input[1];
        if (g_dead == 0) p1 = !p1; else p2 = !p2;
        g_rewinding = true;
        this->storeCheckpoint(cp);
        this->resetLevel();
        this->removeCheckpoint(false);
        this->handleButton(p1, 1, true);
        if (m_gameState.m_isDualMode) this->handleButton(p2, 1, false);
        g_rewinding = false;
    }

    void resetLevel() {
        if (!g_rewinding) {
            g_history.clear();
            g_input[0] = g_input[1] = false;
            g_pending = false;
            g_fails = g_safe = 0;
        }
        PlayLayer::resetLevel();
    }

    void onQuit() {
        g_history.clear();
        g_pending = false;
        PlayLayer::onQuit();
    }
};

// nut FD trong man hinh tam dung
class $modify(FlipPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto winSize = CCDirector::sharedDirector()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});

        auto sprite = ButtonSprite::create("FD");
        sprite->setScale(0.6f);
        auto button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(FlipPauseLayer::onFlipSettings)
        );
        button->setPosition({winSize.width - 40.f, winSize.height * 0.32f});
        menu->addChild(button);
        this->addChild(menu, 10);
    }

    void onFlipSettings(CCObject*) {
        openSettingsPopup(Mod::get());
    }
};
