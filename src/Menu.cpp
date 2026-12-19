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
    CCMenu* s_openMenu = nullptr;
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
        if (s_openMenu) s_openMenu->setVisible(!open);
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
    void makeOpenButton() {
        if (s_openMenu) return;

        // The mod's logo. If it can't be loaded, fall back to a plain letter.
        CCNode* icon = CCSprite::create("logo.png"_spr);
        if (icon) {
            icon->setScale(44.f / icon->getContentSize().height);
        }
        else {
            auto label = CCLabelBMFont::create("F", "bigFont.fnt");
            label->setScale(1.f);
            icon = label;
        }
        auto button = CCMenuItemExt::createSpriteExtra(icon, [](CCMenuItemSpriteExtra*) {
            setMenuOpen(true);
        });

        auto winSize = CCDirector::get()->getWinSize();
        s_openMenu = CCMenu::create();
        s_openMenu->setID("open-button"_spr);
        s_openMenu->setPosition({0.f, 0.f});
        button->setPosition({30.f, winSize.height * 0.62f});
        s_openMenu->addChild(button);
        s_openMenu->setVisible(!s_menuOpen);
        OverlayManager::get()->addChild(s_openMenu, 900);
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
