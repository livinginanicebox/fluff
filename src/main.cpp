#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>

using namespace geode::prelude;

namespace {
    constexpr float kSafetyPadding = 3.f;
    int g_f3Count = 0;
    double g_lastF3 = 0.0;
    bool g_panelOpen = false;
    bool g_firingQueued = false;
    bool g_hasQueuedPress = false;
    bool g_queuedForPlayer1 = true;
    int g_queuedButton = 1;
    int g_queuedTicks = 0;
    GJBaseGameLayer* g_queuedLayer = nullptr;
    float g_horizontalSpeed[2] = { 0.f, 0.f };
    CCPoint g_previousPosition[2] = {};
    bool g_hasPreviousPosition[2] = { false, false };

    bool pathIsBlocked(GJBaseGameLayer* layer, PlayerObject* player, int ticks, float vx) {
        if (!layer || !player || ticks <= 0) return false;
        auto start = player->getPosition();
        float vy = player->m_yVelocity;
        auto box = player->getObjectRect();
        float halfW = box.size.width * .5f, halfH = box.size.height * .5f;
        for (int step = 1; step <= ticks; ++step) {
            float x = start.x + vx * step;
            float y = start.y + vy * step;
            CCRect projected(x - halfW - kSafetyPadding, y - halfH - kSafetyPadding,
                halfW * 2.f + kSafetyPadding * 2.f, halfH * 2.f + kSafetyPadding * 2.f);
            for (auto* object : CCArrayExt<GameObject*>(layer->m_objects)) {
                if (!object || object->m_isDisabled || object->m_isDecoration) continue;
                if (projected.intersectsRect(object->getObjectRect())) return true;
            }
        }
        return false;
    }

    bool shouldBuffer(GJBaseGameLayer* layer, PlayerObject* player, bool player1) {
        if (!player || !Mod::get()->getSettingValue<bool>("enabled")) return false;
        if (player->m_isBall && !Mod::get()->getSettingValue<bool>("ball-mode")) return false;
        int ticks = std::clamp(static_cast<int>(Mod::get()->getSettingValue<int64_t>("ticks")), 1, 64);
        return pathIsBlocked(layer, player, ticks, g_horizontalSpeed[player1 ? 0 : 1]);
    }

    class BufferPanel : public CCLayer {
        CCLabelBMFont* m_tickLabel = nullptr;
        CCLabelBMFont* m_statusLabel = nullptr;
        bool m_dragging = false;
        void setTicks(int value) {
            Mod::get()->setSettingValue<int64_t>("ticks", std::clamp(value, 1, 64));
            refresh();
        }
        void refresh() {
            auto ticks = Mod::get()->getSettingValue<int64_t>("ticks");
            auto enabled = Mod::get()->getSettingValue<bool>("enabled");
            auto ball = Mod::get()->getSettingValue<bool>("ball-mode");
            if (m_tickLabel) m_tickLabel->setString(fmt::format("{} ticks", ticks).c_str());
            if (m_statusLabel) m_statusLabel->setString(fmt::format("BUFFER  {}     BALL  {}", enabled ? "ON" : "OFF", ball ? "ON" : "OFF").c_str());
        }
        void handleAt(CCPoint point) {
            auto size = CCDirector::sharedDirector()->getWinSize();
            float cx = size.width * .5f, cy = size.height * .5f;
            if (point.y > cy + 70 && point.y < cy + 115) {
                if (point.x < cx) setTicks(16); else setTicks(64);
            } else if (point.y > cy + 25 && point.y < cy + 70) {
                float fraction = std::clamp((point.x - (cx - 190.f)) / 380.f, 0.f, 1.f);
                setTicks(1 + static_cast<int>(std::round(fraction * 63.f)));
            } else if (point.y > cy - 70 && point.y < cy + 5) {
                if (point.x < cx) {
                    Mod::get()->setSettingValue<bool>("enabled", !Mod::get()->getSettingValue<bool>("enabled"));
                } else {
                    Mod::get()->setSettingValue<bool>("ball-mode", !Mod::get()->getSettingValue<bool>("ball-mode"));
                }
                refresh();
            } else if (point.y < cy - 145) {
                removeFromParentAndCleanup(true);
                g_panelOpen = false;
            }
        }
    public:
        static BufferPanel* create() {
            auto ret = new BufferPanel();
            if (ret && ret->init()) { ret->autorelease(); return ret; }
            CC_SAFE_DELETE(ret); return nullptr;
        }
        bool init() override {
            if (!CCLayer::init()) return false;
            setTouchEnabled(true); setKeypadEnabled(true);
            auto win = CCDirector::sharedDirector()->getWinSize();
            float cx = win.width * .5f, cy = win.height * .5f;
            addChild(CCLayerColor::create({ 5, 10, 24, 205 }), -1);
            auto card = CCLayerColor::create({ 21, 29, 51, 255 }, 470.f, 390.f);
            card->setPosition({ cx - 235.f, cy - 195.f }); addChild(card);
            auto addLabel = [&](const char* text, const char* font, float scale, CCPoint pos) {
                auto label = CCLabelBMFont::create(text, font); label->setScale(scale); label->setPosition(pos); addChild(label); return label;
            };
            addLabel("PREDICTIVE BUFFER", "bigFont.fnt", .72f, { cx, cy + 155.f });
            addLabel("Hazard-aware input delay", "goldFont.fnt", .46f, { cx, cy + 127.f });
            addLabel("16 TICKS", "bigFont.fnt", .52f, { cx - 100.f, cy + 91.f });
            addLabel("64 TICKS", "bigFont.fnt", .52f, { cx + 100.f, cy + 91.f });
            auto track = CCLayerColor::create({ 66, 82, 112, 255 }, 380.f, 8.f);
            track->setPosition({ cx - 190.f, cy + 51.f }); addChild(track);
            addLabel("DRAG TO SET 1–64 TICKS", "goldFont.fnt", .40f, { cx, cy + 30.f });
            m_tickLabel = addLabel("16 ticks", "bigFont.fnt", .58f, { cx, cy + 5.f });
            addLabel("GENERAL BUFFER", "bigFont.fnt", .48f, { cx - 105.f, cy - 40.f });
            addLabel("BALL BUFFER", "bigFont.fnt", .48f, { cx + 105.f, cy - 40.f });
            m_statusLabel = addLabel("", "goldFont.fnt", .53f, { cx, cy - 72.f });
            addLabel("F3 ×4 on the main menu opens this panel", "goldFont.fnt", .43f, { cx, cy - 130.f });
            addLabel("CLOSE", "bigFont.fnt", .5f, { cx, cy - 165.f });
            refresh(); return true;
        }
        bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
            auto p = touch->getLocation();
            float cy = CCDirector::sharedDirector()->getWinSize().height * .5f;
            m_dragging = p.y > cy + 25.f && p.y < cy + 70.f;
            handleAt(p); return true;
        }
        void ccTouchMoved(CCTouch* touch, CCEvent*) override { if (m_dragging) handleAt(touch->getLocation()); }
        void ccTouchEnded(CCTouch*, CCEvent*) override { m_dragging = false; }
        void keyBackClicked() override { removeFromParentAndCleanup(true); g_panelOpen = false; }
    };

    void openPanel() {
        if (g_panelOpen) return;
        auto scene = CCDirector::sharedDirector()->getRunningScene();
        if (scene) if (auto panel = BufferPanel::create()) { scene->addChild(panel, 9999); g_panelOpen = true; }
    }
}

class $modify(PredictiveMenuLayer, MenuLayer) {
    struct Fields { EventListener<KeyboardInputEvent> listener; };
    bool init() {
        if (!MenuLayer::init()) return false;
        m_fields->listener.bind([](KeyboardInputData& event) {
            if (event.key != cocos2d::KEY_F3 || event.action != KeyboardInputData::Action::Press) return;
            double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
            if (now - g_lastF3 > .8) g_f3Count = 0;
            g_lastF3 = now;
            if (++g_f3Count >= 4) { g_f3Count = 0; openPanel(); }
        });
        m_fields->listener.listen();
        return true;
    }
};

class $modify(PredictivePlayerObject, PlayerObject) {
    struct Fields { CCPoint previous{}; float vx = 0.f; bool initialized = false; };
    void update(float dt) {
        PlayerObject::update(dt);
        auto position = getPosition();
        if (m_fields->initialized) m_fields->vx = position.x - m_fields->previous.x;
        m_fields->previous = position;
        m_fields->initialized = true;
    }
};

class $modify(PredictiveGameLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        if (g_firingQueued) { GJBaseGameLayer::handleButton(down, button, isPlayer1); return; }
        auto* player = isPlayer1 ? m_player1 : m_player2;
        if (down && button == 1 && shouldBuffer(this, player, isPlayer1)) {
            g_hasQueuedPress = true; g_queuedLayer = this; g_queuedForPlayer1 = isPlayer1;
            g_queuedButton = button; g_queuedTicks = 0; return;
        }
        if (!down && g_hasQueuedPress && g_queuedLayer == this && g_queuedForPlayer1 == isPlayer1)
            g_hasQueuedPress = false;
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

class $modify(PredictivePlayLayer, PlayLayer) {
    void update(float dt) {
        PlayLayer::update(dt);
        for (int i = 0; i < 2; ++i) {
            auto* player = i == 0 ? m_player1 : m_player2;
            if (!player) { g_hasPreviousPosition[i] = false; continue; }
            auto pos = player->getPosition();
            if (g_hasPreviousPosition[i]) g_horizontalSpeed[i] = pos.x - g_previousPosition[i].x;
            g_previousPosition[i] = pos; g_hasPreviousPosition[i] = true;
        }
        if (!g_hasQueuedPress || g_queuedLayer != this) return;
        auto* player = g_queuedForPlayer1 ? m_player1 : m_player2;
        int limit = std::clamp(static_cast<int>(Mod::get()->getSettingValue<int64_t>("ticks")), 1, 64);
        ++g_queuedTicks;
        if (!player || !shouldBuffer(this, player, g_queuedForPlayer1) || g_queuedTicks >= limit) {
            auto button = g_queuedButton; auto player1 = g_queuedForPlayer1;
            g_hasQueuedPress = false; g_queuedLayer = nullptr; g_firingQueued = true;
            GJBaseGameLayer::handleButton(true, button, player1);
            g_firingQueued = false;
        }
    }
    void onQuit() {
        if (g_queuedLayer == this) { g_hasQueuedPress = false; g_queuedLayer = nullptr; }
        PlayLayer::onQuit();
    }
};
