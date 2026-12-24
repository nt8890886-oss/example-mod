#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <deque>

using namespace geode::prelude;

struct Frame {
    Ref<CheckpointObject> cp;
    bool p1, p2;   // nut dang giu tai frame do
};
static std::deque<Frame> g_history;
static bool g_input[2] = {false, false};  // nut dang giu trong game
static bool g_pending = false;            // sap chet, can lui
static bool g_rewinding = false;
static int g_blocked = 0;                 // so lan da chan chet
static int g_dead = 0;                    // nguoi choi nao sap chet
static int g_depth = 0;                   // dang lui sau bao nhieu frame                   // so lan ket lien tiep
static float g_deathX = 0.f;              // cho xa nhat tung chet

// cube va wave/UFO bat tat rieng
static bool supported(PlayerObject* p) {
    bool cube = !p->m_isShip && !p->m_isBird && !p->m_isBall && !p->m_isDart &&
        !p->m_isRobot && !p->m_isSpider && !p->m_isSwing;
    if (cube) return Mod::get()->getSettingValue<bool>("cube");
    return (p->m_isDart || p->m_isBird) && Mod::get()->getSettingValue<bool>("wave-ufo");
}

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
        if (!p || !supported(p)) return;

        // da vuot qua cho chet thi tinh lai tu dau
        if (p->getPositionX() > g_deathX + 30.f) g_depth = 0;
        if (auto cp = pl->createCheckpoint()) {
            g_history.push_back({cp, g_input[0], g_input[1]});
            if (g_history.size() > 240) g_history.pop_front();
        }
    }
};

// dung nhan vat ngay khi vua chan cai chet, khong cho di xuyen
class $modify(PlayerObject) {
    void update(float dt) {
        auto pl = PlayLayer::get();
        if (g_pending && pl && (this == pl->m_player1 || this == pl->m_player2)) return;
        PlayerObject::update(dt);
    }
};

class $modify(PlayLayer) {
    // dong chu trang thai de biet mod co chay khong
    void showStatus() {
        auto label = static_cast<CCLabelBMFont*>(this->getChildByID("status"_spr));
        if (!label) {
            label = CCLabelBMFont::create("", "bigFont.fnt");
            label->setID("status"_spr);
            label->setScale(0.35f);
            label->setPosition({CCDirector::sharedDirector()->getWinSize().width / 2, 20.f});
            this->addChild(label, 1000);
        }
        std::string text = "FD OFF";
        if (!m_isPracticeMode) text = "FD: hay bat Practice";
        else if (active()) text = fmt::format("auto gap by claude AI sigma | chan {} | lui {} | luu {}", g_blocked, g_depth, g_history.size());
        label->setString(text.c_str());
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (active() && object != m_anticheatSpike && player &&
            supported(player) && !g_history.empty()) {
            // chan cai chet, lui lai sau khi het khung hinh
            if (!g_pending) ++g_blocked;
            if (!g_pending) g_dead = player == m_player2 ? 1 : 0;
            g_pending = true;
            return;
        }
        PlayLayer::destroyPlayer(player, object);
    }

    // xoay hinh cube lien tuc (chi la hinh anh, khong doi va cham)
    void spinCube(PlayerObject* p, float dt) {
        if (!p || !p->m_mainLayer) return;
        bool cube = !p->m_isShip && !p->m_isBird && !p->m_isBall && !p->m_isDart &&
            !p->m_isRobot && !p->m_isSpider && !p->m_isSwing;
        if (cube && Mod::get()->getSettingValue<bool>("cube-spin")) {
            p->m_mainLayer->setRotation(p->m_mainLayer->getRotation() + 360.f * dt);
        } else {
            p->m_mainLayer->setRotation(0.f);
        }
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        this->showStatus();
        this->spinCube(m_player1, dt);
        this->spinCube(m_player2, dt);
        if (!g_pending) return;
        g_pending = false;
        if (g_history.empty()) return;

        // moi lan van ket thi lui them 1 frame
        g_deathX = std::max(g_deathX, (g_dead ? m_player2 : m_player1)->getPositionX());
        int base = Mod::get()->getSettingValue<int64_t>("backstep");
        int back = base + g_depth;
        g_depth = (g_depth + 1) % 120;
        while (back-- > 1 && g_history.size() > 1) g_history.pop_back();
        Frame frame = g_history.back();
        Ref<CheckpointObject> cp = frame.cp;

        // dao nut so voi frame duoc lui ve
        bool p1 = frame.p1;
        bool p2 = frame.p2;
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
            g_depth = g_blocked = 0;
            g_deathX = 0.f;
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
