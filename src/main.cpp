#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <algorithm>
#include <chrono>

using namespace geode::prelude;

namespace {
    constexpr float kSafetyPadding = 3.f;
    int g_f3Count = 0;
    double g_lastF3 = 0.0;
    bool g_panelOpen = false;

    bool pathIsBlocked(PlayLayer* layer, PlayerObject* player, int ticks) {
        if (!layer || !player || ticks <= 0) return false;
        auto start = player->getPosition();
        float vx = player->m_xVelocity;
        float vy = player->m_yVelocity;
        auto box = player->getObjectRect();
        float halfW = box.size.width * .5f, halfH = box.size.height * .5f;
        for (int step = 1; step <= ticks; ++step) {
            float x = start.x + vx * step, y = start.y + vy * step;
            CCRect projected(x - halfW - kSafetyPadding, y - halfH - kSafetyPadding,
                halfW * 2.f + kSafetyPadding * 2.f, halfH * 2.f + kSafetyPadding * 2.f);
            for (auto* object : CCArrayExt<GameObject*>(layer->m_objects)) {
                if (!object || object->m_isDisabled || object->m_isDecoration) continue;
                if (projected.intersectsRect(object->getObjectRect())) return true;
            }
        }
        return false;
    }

    bool shouldBuffer(PlayLayer* layer, PlayerObject* player) {
        if (!Mod::get()->getSettingValue<bool>("enabled")) return false;
        if (player && player->m_isBall && !Mod::get()->getSettingValue<bool>("ball-mode")) return false;
        int ticks = std::clamp(static_cast<int>(Mod::get()->getSettingValue<int64_t>("ticks")), 1, 64);
        return pathIsBlocked(layer, player, ticks);
    }

    class BufferPanel : public CCLayer {
        CCLabelBMFont* m_tickLabel = nullptr;
        CCLabelBMFont* m_statusLabel = nullptr;
        bool m_dragging = false;

        void setTicks(int value) {
            value = std::clamp(value, 1, 64);
            Mod::get()->setSettingValue<int64_t>("ticks", value);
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
                // Preset cards
                if (point.x < cx) setTicks(16); else setTicks(64);
            } else if (point.y > cy + 25 && point.y < cy + 70) {
                // Slider range: 1 to 64 ticks
                float fraction = std::clamp((point.x - (cx - 190.f)) / 380.f, 0.f, 1.f);
                setTicks(1 + static_cast<int>(std::round(fraction * 63.f)));
            } else if (point.y > cy - 70 && point.y < cy + 5) {
                if (point.x < cx) {
                    bool value = Mod::get()->getSettingValue<bool>("enabled");
                    Mod::get()->setSettingValue<bool>("enabled", !value);
                } else {
                    bool value = Mod::get()->getSettingValue<bool>("ball-mode");
                    Mod::get()->setSettingValue<bool>("ball-mode", !value);
                }
                refresh();
            } else if (point.y < cy - 145 || (point.y < cy - 70 && point.x > cx + 140)) {
                removeFromParentAndCleanup(true);
                g_panelOpen = false;
            }
        }
    public:
        static BufferPanel* create() {
            auto ret = new BufferPanel();
            if (ret && ret->init()) { ret->autorelease(); return ret; }
            CC_SAFE_DELETE(ret);
            return nullptr;
        }
        bool init() override {
            if (!CCLayer::init()) return false;
            setTouchEnabled(true);
            setKeypadEnabled(true);
            auto win = CCDirector::sharedDirector()->getWinSize();
            float cx = win.width * .5f, cy = win.height * .5f;
            auto dim = CCLayerColor::create({ 5, 10, 24, 205 });
            addChild(dim, -1);
            auto card = CCLayerColor::create({ 21, 29, 51, 255 }, 470.f, 390.f);
            card->setPosition({ cx - 235.f, cy - 195.f }); addChild(card);
            auto title = CCLabelBMFont::create("PREDICTIVE BUFFER", "bigFont.fnt");
            title->setScale(.72f); title->setPosition({ cx, cy + 155.f }); addChild(title);
            auto subtitle = CCLabelBMFont::create("Avoid presses that lead straight into danger", "goldFont.fnt");
            subtitle->setScale(.43f); subtitle->setPosition({ cx, cy + 127.f }); addChild(subtitle);

            auto preset16 = CCLabelBMFont::create("16 TICKS", "bigFont.fnt");
            preset16->setScale(.52f); preset16->setPosition({ cx - 100.f, cy + 91.f }); addChild(preset16);
            auto preset64 = CCLabelBMFont::create("64 TICKS", "bigFont.fnt");
            preset64->setScale(.52f); preset64->setPosition({ cx + 100.f, cy + 91.f }); addChild(preset64);

            auto track = CCLayerColor::create({ 66, 82, 112, 255 }, 380.f, 8.f);
            track->setPosition({ cx - 190.f, cy + 51.f }); addChild(track);
            auto hint = CCLabelBMFont::create("DRAG THE SLIDER TO SET 1–64 TICKS", "goldFont.fnt");
            hint->setScale(.40f); hint->setPosition({ cx, cy + 30.f }); addChild(hint);
            m_tickLabel = CCLabelBMFont::create("16 ticks", "bigFont.fnt");
            m_tickLabel->setScale(.58f); m_tickLabel->setPosition({ cx, cy + 5.f }); addChild(m_tickLabel);

            auto buffer = CCLabelBMFont::create("GENERAL BUFFER", "bigFont.fnt");
            buffer->setScale(.48f); buffer->setPosition({ cx - 105.f, cy - 40.f }); addChild(buffer);
            auto ball = CCLabelBMFont::create("BALL BUFFER", "bigFont.fnt");
            ball->setScale(.48f); ball->setPosition({ cx + 105.f, cy - 40.f }); addChild(ball);
            m_statusLabel = CCLabelBMFont::create("", "goldFont.fnt");
            m_statusLabel->setScale(.53f); m_statusLabel->setPosition({ cx, cy - 72.f }); addChild(m_statusLabel);
            auto note = CCLabelBMFont::create("F3 ×4 on the main menu opens this panel", "goldFont.fnt");
            note->setScale(.43f); note->setPosition({ cx, cy - 130.f }); addChild(note);
            auto close = CCLabelBMFont::create("CLOSE", "bigFont.fnt");
            close->setScale(.5f); close->setPosition({ cx, cy - 165.f }); addChild(close);
            refresh();
            return true;
        }
        bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
            auto p = touch->getLocation();
            auto win = CCDirector::sharedDirector()->getWinSize();
            float cy = win.height * .5f;
            m_dragging = p.y > cy + 25.f && p.y < cy + 70.f;
            handleAt(p);
            return true;
        }
        void ccTouchMoved(CCTouch* touch, CCEvent*) override {
            if (m_dragging) handleAt(touch->getLocation());
        }
        void ccTouchEnded(CCTouch*, CCEvent*) override { m_dragging = false; }
        void keyBackClicked() override { removeFromParentAndCleanup(true); g_panelOpen = false; }
    };

    void openPanel() {
        if (g_panelOpen) return;
        auto scene = CCDirector::sharedDirector()->getRunningScene();
        if (!scene) return;
        if (auto panel = BufferPanel::create()) {
            scene->addChild(panel, 9999);
            g_panelOpen = true;
        }
    }
}

class $modify(PredictiveMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        m_fields->m_f3Listener.bind([](KeyboardEvent* event) {
            if (!event->down || event->key != KEY_F3) return;
            double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
            if (now - g_lastF3 > .8) g_f3Count = 0;
            g_lastF3 = now;
            if (++g_f3Count >= 4) { g_f3Count = 0; openPanel(); }
        });
        m_fields->m_f3Listener.listen();
        return true;
    }
    struct Fields { EventListener<KeyboardEvent> m_f3Listener; };
};

class $modify(PredictivePlayLayer, PlayLayer) {
    struct Fields { bool queued = false; bool player2 = false; int button = 0; int ticks = 0; };

    void pushButton(int button, bool player1) {
        auto* player = player1 ? m_player1 : m_player2;
        if (!shouldBuffer(this, player)) { PlayLayer::pushButton(button, player1); return; }
        m_fields->queued = true;
        m_fields->player2 = !player1;
        m_fields->button = button;
        m_fields->ticks = 0;
    }
    void releaseButton(int button, bool player1) {
        PlayLayer::releaseButton(button, player1);
        if (m_fields->queued && m_fields->button == button && m_fields->player2 == !player1)
            m_fields->queued = false;
    }
    void update(float dt) {
        PlayLayer::update(dt);
        if (!m_fields->queued) return;
        auto* player = m_fields->player2 ? m_player2 : m_player1;
        int limit = std::clamp(static_cast<int>(Mod::get()->getSettingValue<int64_t>("ticks")), 1, 64);
        ++m_fields->ticks;
        if (!player || !shouldBuffer(this, player) || m_fields->ticks >= limit) {
            int button = m_fields->button;
            bool player1 = !m_fields->player2;
            m_fields->queued = false;
            PlayLayer::pushButton(button, player1);
        }
    }
};
