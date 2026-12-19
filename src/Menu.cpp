#include "Hacks.hpp"
#include "Blur.hpp"
#include "macro/Macro.hpp"
#include "ui/MenuUI.hpp"

#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/OverlayManager.hpp>
#include <imgui-cocos.hpp>

using namespace geode::prelude;

// Connects the menu (src/ui/MenuUI.cpp) to GD: opening it with the keybind
// (or the floating button on phones), saving values, the background blur,
// the UI size and the mouse cursor.

namespace {
    bool s_menuOpen = false;

#ifdef GEODE_IS_MOBILE
    // Round button that opens the menu on touch screens (there is no
    // keyboard to press Insert on). Hidden while the menu is open.
    // It is drawn and moved by FloatingButton, further down.
    CCNode* s_openButton = nullptr;
#endif

    // How big the menu is drawn. One ImGui unit is this many screen pixels.
    // The "ui-scale" setting wins when it is above 0. Otherwise phones get a
    // size based on screen height (the menu is laid out for about 600 units
    // of height), and desktop stays at 1.
    float computeUIScale() {
        double custom = Mod::get()->getSettingValue<double>("ui-scale");
        if (custom > 0.0) {
            return static_cast<float>(std::clamp(custom, 0.5, 6.0));
        }
#ifdef GEODE_IS_MOBILE
        auto* view = CCDirector::get()->getOpenGLView();
        if (!view) return 1.f;
        auto frame = view->getFrameSize() * utils::getDisplayFactor();
        return std::clamp(frame.height / 600.f, 1.f, 4.f);
#else
        return 1.f;
#endif
    }

    void setMenuOpen(bool open) {
        s_menuOpen = open;
        hacks::menuOpen = open;
        ImGuiCocos::get().setVisible(open);
#ifdef GEODE_IS_MOBILE
        // On a phone the menu takes every touch while it is open, so
        // tapping it never presses buttons in the game underneath.
        ImGuiCocos::get().setInputMode(open ? ImGuiCocos::InputMode::Blocking : ImGuiCocos::InputMode::Default);
        if (s_openButton) s_openButton->setVisible(!open);
#else
        if (open) {
            PlatformToolbox::showCursor();
        }
        else if (auto pl = PlayLayer::get(); pl && !pl->m_isPaused) {
            // Back in an unpaused level: hide the cursor again.
            PlatformToolbox::hideCursor();
        }
#endif
    }

#ifdef GEODE_IS_MOBILE
    // The round button on the left. Tap it to open the menu, drag it to move
    // it. Its size is the "button-scale" setting, and where you leave it is
    // remembered.
    class FloatingButton : public CCLayer {
        CCNode* m_icon = nullptr;
        float m_baseScale = 1.f;   // makes the picture about kSize points wide
        float m_userScale = 1.f;   // the "button-scale" setting
        bool m_pressed = false;
        bool m_dragged = false;
        CCPoint m_touchStart;
        CCPoint m_grabOffset;

        static constexpr float kSize = 44.f;

        float radius() const {
            // A little bigger than the picture, so it is easy to hit.
            return kSize * m_userScale * 0.5f + 8.f;
        }

        void applyScale(float pressedFactor) {
            m_icon->setScale(m_baseScale * m_userScale * pressedFactor);
        }

        CCPoint clampToScreen(CCPoint pos) const {
            auto winSize = CCDirector::get()->getWinSize();
            float r = kSize * m_userScale * 0.5f;
            return {
                std::clamp(pos.x, r, std::max(r, winSize.width - r)),
                std::clamp(pos.y, r, std::max(r, winSize.height - r))
            };
        }

        void savePosition() {
            auto pos = this->getPosition();
            Mod::get()->setSavedValue("button-x", pos.x);
            Mod::get()->setSavedValue("button-y", pos.y);
        }

    public:
        static FloatingButton* create() {
            auto ret = new FloatingButton();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        bool init() override {
            if (!CCLayer::init()) return false;

            // The mod's logo. If it can't be loaded, fall back to a plain letter.
            m_icon = CCSprite::create("logo.png"_spr);
            if (!m_icon) {
                m_icon = CCLabelBMFont::create("F", "bigFont.fnt");
            }
            m_baseScale = kSize / std::max(1.f, m_icon->getContentSize().height);
            m_icon->setPosition({0.f, 0.f});
            this->addChild(m_icon);

            m_userScale = static_cast<float>(Mod::get()->getSettingValue<double>("button-scale"));
            this->applyScale(1.f);

            // Where it was left last time (or the left edge, a bit above the middle).
            auto winSize = CCDirector::get()->getWinSize();
            this->setPosition(this->clampToScreen({
                Mod::get()->getSavedValue<float>("button-x", 30.f),
                Mod::get()->getSavedValue<float>("button-y", winSize.height * 0.62f)
            }));

            // One finger at a time, above the game's own touches.
            this->setTouchMode(kCCTouchesOneByOne);
            this->setTouchPriority(-512);
            this->setTouchEnabled(true);
            return true;
        }

        void setUserScale(float scale) {
            m_userScale = std::clamp(scale, 0.3f, 3.f);
            this->applyScale(1.f);
            this->setPosition(this->clampToScreen(this->getPosition()));
        }

        bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
            if (!this->isVisible() || s_menuOpen) return false;
            auto location = touch->getLocation();
            if (ccpDistance(location, this->getPosition()) > this->radius()) return false;
            m_pressed = true;
            m_dragged = false;
            m_touchStart = location;
            m_grabOffset = this->getPosition() - location;
            this->applyScale(0.9f);
            return true;
        }

        void ccTouchMoved(CCTouch* touch, CCEvent*) override {
            if (!m_pressed) return;
            auto location = touch->getLocation();
            // A small wobble of the finger still counts as a tap.
            if (!m_dragged && ccpDistance(location, m_touchStart) > 10.f) {
                m_dragged = true;
            }
            if (m_dragged) {
                this->setPosition(this->clampToScreen(location + m_grabOffset));
            }
        }

        void ccTouchEnded(CCTouch*, CCEvent*) override {
            if (!m_pressed) return;
            m_pressed = false;
            this->applyScale(1.f);
            if (m_dragged) {
                this->savePosition();
            }
            else {
                setMenuOpen(true);
            }
        }

        void ccTouchCancelled(CCTouch*, CCEvent*) override {
            if (!m_pressed) return;
            m_pressed = false;
            this->applyScale(1.f);
            if (m_dragged) this->savePosition();
        }
    };

    void makeOpenButton() {
        if (s_openButton) return;
        auto button = FloatingButton::create();
        if (!button) return;
        button->setID("open-button"_spr);
        button->setVisible(!s_menuOpen);
        OverlayManager::get()->addChild(button, 900);
        s_openButton = button;
    }
#endif

    ui::MacroHost makeMacroHost() {
        ui::MacroHost m;
        m.state = [] { return static_cast<int>(macro::state()); };
        m.setState = [](int state) { macro::setState(static_cast<macro::State>(state)); };
        m.inputCount = [] { return static_cast<int>(macro::current().inputs.size()); };
        m.playIndex = [] { return static_cast<int>(macro::playIndex()); };
        m.levelName = [] { return macro::current().levelName.c_str(); };
        m.clear = [] { macro::clear(); };
        m.fileCount = [] { return static_cast<int>(macro::files().size()); };
        m.fileName = [](int i) { return macro::files()[static_cast<std::size_t>(i)].c_str(); };
        m.refresh = [] { macro::refreshFiles(); };
        m.save = [](char const* name) { return macro::save(name); };
        m.load = [](char const* name) { return macro::load(name); };
        m.remove = [](char const* name) { return macro::remove(name); };
#ifndef GEODE_IS_MOBILE
        // No file manager to open from inside the game on a phone.
        m.openFolder = [] { macro::openFolder(); };
#endif
        m.message = [] { return macro::message().c_str(); };
        return m;
    }

    ui::Host makeHost() {
        ui::Host host;
        host.flag = [](char const* key) { return hacks::flag(key); };
        host.value = [](char const* key) { return hacks::value(key); };
        host.activeCount = [] { return hacks::activeCount(); };
        host.speed = &hacks::speed;
        host.fpsCap = &hacks::fpsCap;
        host.accent = hacks::accent;
        host.glassOpacity = &hacks::glassOpacity;
        static std::string const version = Mod::get()->getVersion().toVString();
        host.version = version.c_str();
        host.onChange = [] {
            hacks::updateFpsLabel();
            hacks::applyFpsCap();
            hacks::save();
        };
        host.onTabChange = [](int index) {
            Mod::get()->setSavedValue("last-tab", index);
        };
        host.onClose = [] { setMenuOpen(false); };
        static ui::MacroHost const macroHost = makeMacroHost();
        host.macro = &macroHost;
#ifdef FROSTBYTE_LITE
        host.title = "Frostbyte Menu Lite";
#else
        host.blurTexture = [] { return blur::texture(); };
#endif
        return host;
    }
}

$on_mod(Loaded) {
    hacks::load();
    hacks::updateFpsLabel();
    if (hacks::fpsUnlock) hacks::applyFpsCap();
    ui::setTab(Mod::get()->getSavedValue<int>("last-tab", 0));
    macro::refreshFiles();

    ImGuiCocos::get()
        .setup([] {
            // Runs again whenever ImGui reloads (e.g. toggling fullscreen).
            ui::loadFonts();
            ui::applyStyle();
            blur::reset();
#ifdef GEODE_IS_MOBILE
            // The menu takes all touches while it is open.
            ImGuiCocos::get().setInputMode(
                s_menuOpen ? ImGuiCocos::InputMode::Blocking : ImGuiCocos::InputMode::Default
            );
#else
            // Clicks outside the menu go through to the game.
            ImGuiCocos::get().setInputMode(ImGuiCocos::InputMode::Default);
#endif
            ImGuiCocos::get().setVisible(s_menuOpen);
        })
        .setPreDrawCall([] {
            // Runs before ImGui starts its frame, so the new size is used at once.
            ImGuiCocos::get().setUIScale(computeUIScale());
#ifndef FROSTBYTE_LITE
            if (s_menuOpen && ImGuiCocos::get().isInitialized()) {
                blur::capture();
            }
#endif
        })
        .draw([] {
            static ui::Host const host = makeHost();
            ui::draw(host);
        });

#ifdef GEODE_IS_MOBILE
    listenForSettingChanges<double>("button-scale", [](double scale) {
        if (s_openButton) {
            static_cast<FloatingButton*>(s_openButton)->setUserScale(static_cast<float>(scale));
        }
    });
#endif

    listenForKeybindSettingPresses("toggle-menu", [](Keybind const&, bool down, bool repeat, double) {
        if (down && !repeat && ImGuiCocos::get().isInitialized()) {
            setMenuOpen(!s_menuOpen);
        }
    });
}

#ifdef GEODE_IS_MOBILE
// The button is made once the main menu shows up, when GD's textures are
// loaded. (Making it when the mod loads is too early to find any picture.)
class $modify(FBMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        makeOpenButton();
        return true;
    }
};
#endif
