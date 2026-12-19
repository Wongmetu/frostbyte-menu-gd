#define IMGUI_DEFINE_MATH_OPERATORS
#include "MenuUI.hpp"

#include <imgui.h>
#include <algorithm>
#include <cfloat>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <filesystem>
#include <initializer_list>

// The hack menu's look and layout. Tabs on the left, the selected tab's
// options on the right, all over a blur of whatever is behind the window.
// To add a feature: add a line to one of the draw*() functions below and a
// pointer in ui::Host. To add a tab: add an entry to kTabs.
//
// No GD or Geode code in here: the preview app builds this file too.

namespace {
    int s_currentTab = 0;
    ImFont* s_font = nullptr;
    ImFont* s_bold = nullptr;
    ui::Host const* s_ui = nullptr;
    char s_search[64] = "";  // filters the hacks in the open tab
    int s_matches = 0;       // how many rows the search let through this frame

    void changed() {
        if (s_ui->onChange) s_ui->onChange();
    }
    // ---------- palette ----------

    ImVec4 rgb(int r, int g, int b, float a = 1.f) {
        return ImVec4(r / 255.f, g / 255.f, b / 255.f, a);
    }
    ImU32 col(int r, int g, int b, float a = 1.f) {
        return ImGui::GetColorU32(rgb(r, g, b, a));
    }

    // Night glass with an ice accent (the accent can be changed in the Menu tab).
    const ImVec4 kIce = rgb(143, 227, 255);
    ImVec4 accentVec(float a = 1.f) {
        if (s_ui && s_ui->accent) return {s_ui->accent[0], s_ui->accent[1], s_ui->accent[2], a};
        return {kIce.x, kIce.y, kIce.z, a};
    }
    const ImVec4 kText = rgb(236, 240, 252);
    const ImVec4 kMuted = rgb(142, 147, 176);
    ImU32 glassTint()   { return col(16, 18, 42, s_ui && s_ui->glassOpacity ? *s_ui->glassOpacity : 0.62f); }
    ImU32 panelTint()   { return col(255, 255, 255, 0.045f); }
    ImU32 frostRim()    { return col(255, 255, 255, 0.20f); }
    ImU32 frostInner()  { return col(255, 255, 255, 0.06f); }
    ImU32 catchLight()  { return col(255, 255, 255, 0.45f); }
    ImU32 iceU32(float a) { return ImGui::GetColorU32(accentVec(a)); }

    constexpr float kWindowRounding = 18.f;
    constexpr float kPanelRounding = 14.f;
    constexpr float kTabRounding = 11.f;
    constexpr float kHeaderHeight = 52.f;

    // ---------- fonts & style ----------

    void loadFonts() {
        auto& io = ImGui::GetIO();
        s_font = s_bold = nullptr;
#ifdef _WIN32
        // Segoe UI ships with every Windows install.
        std::filesystem::path dir = "C:\\Windows\\Fonts";
        if (std::filesystem::exists(dir / "segoeui.ttf")) {
            s_font = io.Fonts->AddFontFromFileTTF((dir / "segoeui.ttf").string().c_str(), 17.f);
        }
        if (std::filesystem::exists(dir / "seguisb.ttf")) {
            s_bold = io.Fonts->AddFontFromFileTTF((dir / "seguisb.ttf").string().c_str(), 17.f);
        }
#elif defined(__ANDROID__)
        // Android ships Roboto in /system/fonts. Use the first one that exists.
        auto load = [&io](std::initializer_list<char const*> names) -> ImFont* {
            for (auto name : names) {
                std::string path = std::string("/system/fonts/") + name;
                std::error_code ec;
                if (!std::filesystem::exists(path, ec)) continue;
                if (auto* font = io.Fonts->AddFontFromFileTTF(path.c_str(), 17.f)) return font;
            }
            return nullptr;
        };
        s_font = load({"Roboto-Regular.ttf", "RobotoStatic-Regular.ttf", "NotoSans-Regular.ttf", "DroidSans.ttf"});
        s_bold = load({"Roboto-Medium.ttf", "RobotoStatic-Medium.ttf", "Roboto-Bold.ttf", "NotoSans-Bold.ttf", "DroidSans-Bold.ttf"});
#endif
        if (!s_font) s_font = io.Fonts->AddFontDefault();
        if (!s_bold) s_bold = s_font;
        io.FontDefault = s_font;
    }

    void applyStyle() {
        auto& style = ImGui::GetStyle();
        style.WindowRounding = kWindowRounding;
        style.ChildRounding = kPanelRounding;
        style.FrameRounding = 9.f;
        style.GrabRounding = 9.f;
        style.PopupRounding = 12.f;
        style.ScrollbarRounding = 9.f;
        style.WindowBorderSize = 0.f;
        style.ChildBorderSize = 0.f;
        style.FrameBorderSize = 0.f;
        style.WindowPadding = {16.f, 14.f};
        style.FramePadding = {10.f, 6.f};
        style.ItemSpacing = {10.f, 8.f};
        style.GrabMinSize = 14.f;
        style.ScrollbarSize = 10.f;
#ifdef __ANDROID__
        // Fingers are bigger than a mouse cursor: a wide scrollbar to drag,
        // a fatter slider handle, and some slack around every widget.
        style.ScrollbarSize = 26.f;
        style.GrabMinSize = 24.f;
        style.TouchExtraPadding = {6.f, 6.f};
#endif

        auto* c = style.Colors;
        c[ImGuiCol_Text]              = kText;
        c[ImGuiCol_TextDisabled]      = kMuted;
        c[ImGuiCol_WindowBg]          = rgb(0, 0, 0, 0.f); // drawn by hand (blur + tint)
        c[ImGuiCol_ChildBg]           = rgb(0, 0, 0, 0.f);
        c[ImGuiCol_PopupBg]           = rgb(20, 22, 44, 0.96f);
        c[ImGuiCol_Border]            = rgb(255, 255, 255, 0.10f);
        c[ImGuiCol_FrameBg]           = rgb(255, 255, 255, 0.07f);
        c[ImGuiCol_FrameBgHovered]    = rgb(255, 255, 255, 0.11f);
        c[ImGuiCol_FrameBgActive]     = rgb(255, 255, 255, 0.14f);
        c[ImGuiCol_SliderGrab]        = kIce;
        c[ImGuiCol_SliderGrabActive]  = rgb(200, 242, 255);
        c[ImGuiCol_Button]            = rgb(255, 255, 255, 0.07f);
        c[ImGuiCol_ButtonHovered]     = rgb(255, 255, 255, 0.12f);
        c[ImGuiCol_ButtonActive]      = rgb(143, 227, 255, 0.35f);
        c[ImGuiCol_ScrollbarBg]       = rgb(0, 0, 0, 0.f);
        c[ImGuiCol_ScrollbarGrab]     = rgb(255, 255, 255, 0.12f);
        c[ImGuiCol_ResizeGrip]        = rgb(0, 0, 0, 0.f);
        c[ImGuiCol_ResizeGripHovered] = rgb(143, 227, 255, 0.4f);
        c[ImGuiCol_ResizeGripActive]  = kIce;
    }

    // ---------- glass ----------

    // Blurred game behind a rect, using the screen-sized blur texture.
    void drawBlur(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding) {
        unsigned tex = s_ui && s_ui->blurTexture ? s_ui->blurTexture() : 0;
        if (!tex) return;
        auto size = ImGui::GetIO().DisplaySize;
        // GL textures are bottom-up, ImGui is top-down.
        ImVec2 uv0 = {min.x / size.x, 1.f - min.y / size.y};
        ImVec2 uv1 = {max.x / size.x, 1.f - max.y / size.y};
        dl->AddImageRounded(static_cast<ImTextureID>(static_cast<intptr_t>(tex)), min, max, uv0, uv1, IM_COL32_WHITE, rounding);
    }

    // White rounded rect whose alpha fades from `topAlpha` to 0 down its
    // height. Drawn as one shape and shaded per vertex, so there's no banding.
    void verticalFade(ImDrawList* dl, ImVec2 min, ImVec2 max, float topAlpha, float rounding) {
        int start = dl->VtxBuffer.Size;
        dl->AddRectFilled(min, max, IM_COL32_WHITE, rounding, ImDrawFlags_RoundCornersTop);
        float height = std::max(1.f, max.y - min.y);
        for (int i = start; i < dl->VtxBuffer.Size; ++i) {
            auto& v = dl->VtxBuffer[i];
            float t = std::clamp((v.pos.y - min.y) / height, 0.f, 1.f);
            // Ease out so the fade has no visible edge where it ends.
            float a = topAlpha * (1.f - t) * (1.f - t);
            float edge = static_cast<float>((v.col >> IM_COL32_A_SHIFT) & 0xFF) / 255.f; // AA fringe
            v.col = (v.col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a * edge * 255.f + 0.5f) << IM_COL32_A_SHIFT);
        }
    }

    // The frosted edge: soft outer shadow, bright rim, faint inner rim and a
    // catch light along the top edge.
    void drawFrost(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, bool shadow) {
        if (shadow) {
            auto* bg = ImGui::GetBackgroundDrawList();
            for (int i = 1; i <= 12; ++i) {
                float t = 1.f - i / 12.f;
                bg->AddRect(min - ImVec2(i, i - 4.f), max + ImVec2(i, i + 4.f),
                    col(0, 0, 0, 0.05f * t), rounding + i, 0, 2.f);
            }
        }
        // Frosted sheen: lighter at the top, fading smoothly down.
        verticalFade(dl, min, {max.x, min.y + (max.y - min.y) * 0.6f}, 0.07f, rounding);

        dl->AddRect(min + ImVec2(0.5f, 0.5f), max - ImVec2(0.5f, 0.5f), frostRim(), rounding, 0, 1.25f);
        dl->AddRect(min + ImVec2(2.f, 2.f), max - ImVec2(2.f, 2.f), frostInner(), rounding - 1.5f, 0, 1.f);

        float inset = rounding * 0.9f;
        dl->AddRectFilledMultiColor(
            {min.x + inset, min.y + 0.5f}, {(min.x + max.x) / 2.f, min.y + 1.6f},
            col(255, 255, 255, 0.f), catchLight(), catchLight(), col(255, 255, 255, 0.f));
        dl->AddRectFilledMultiColor(
            {(min.x + max.x) / 2.f, min.y + 0.5f}, {max.x - inset, min.y + 1.6f},
            catchLight(), col(255, 255, 255, 0.f), col(255, 255, 255, 0.f), catchLight());
    }

    // ---------- widgets ----------

    float approach(ImGuiID id, float target, float speed = 14.f) {
        auto* storage = ImGui::GetStateStorage();
        float v = storage->GetFloat(id, target);
        bool* anim = s_ui && s_ui->flag ? s_ui->flag("animations") : nullptr;
        bool animate = !anim || *anim;
        v = animate ? v + (target - v) * std::min(1.f, ImGui::GetIO().DeltaTime * speed) : target;
        storage->SetFloat(id, v);
        return v;
    }

    ImVec4 mix(ImVec4 a, ImVec4 b, float t) {
        return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
    }

    // Pill switch with a sliding knob.
    bool toggleSwitch(char const* id, bool* value) {
        ImVec2 size = {42.f, 24.f};
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool clicked = ImGui::InvisibleButton(id, size);
        if (clicked) *value = !*value;
        bool hovered = ImGui::IsItemHovered();

        float t = approach(ImGui::GetItemID(), *value ? 1.f : 0.f);
        auto* dl = ImGui::GetWindowDrawList();
        float r = size.y / 2.f;

        ImVec4 off = rgb(255, 255, 255, hovered ? 0.16f : 0.11f);
        ImVec4 on = accentVec(hovered ? 0.95f : 0.85f);
        dl->AddRectFilled(p, p + size, ImGui::GetColorU32(mix(off, on, t)), r);
        dl->AddRect(p, p + size, col(255, 255, 255, 0.14f), r);

        ImVec2 knob = {p.x + r + t * (size.x - size.y), p.y + r};
        dl->AddCircleFilled(knob + ImVec2(0.f, 1.f), r - 3.f, col(0, 0, 0, 0.25f));
        dl->AddCircleFilled(knob, r - 3.5f, ImGui::GetColorU32(mix(rgb(220, 226, 245), rgb(255, 255, 255), t)));
        return clicked;
    }

    // Case-insensitive "does the search box text appear in this label".
    bool matches(char const* label) {
        if (!s_search[0]) return true;
        // Counts what got through, for the "nothing matches" line.
        std::string hay = label, needle = s_search;
        for (auto& c : hay) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (auto& c : needle) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        bool found = hay.find(needle) != std::string::npos;
        if (found) ++s_matches;
        return found;
    }

    // Muted label for a control that isn't a switch.
    void fieldLabel(char const* text) {
        ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
    }

    // One option: name, a short description under it, switch on the right.
    void option(char const* label, bool* value, char const* description) {
        if (!value || !matches(label)) return;
        ImGui::PushID(label);
        float width = ImGui::GetContentRegionAvail().x;
        ImVec2 start = ImGui::GetCursorPos();

        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(start.x + width - 60.f);
        ImGui::TextUnformatted(label);
        ImGui::PushFont(nullptr, 14.f);
        ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
        ImGui::TextUnformatted(description);
        ImGui::PopStyleColor();
        ImGui::PopFont();
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
        float height = ImGui::GetItemRectSize().y;

        ImGui::SetCursorPos({start.x + width - 44.f, start.y + (height - 24.f) / 2.f});
        if (toggleSwitch("##switch", value)) {
            changed();
        }

        // Move back under the label, then submit a real item for the gap so
        // ImGui knows how far the content reaches.
        ImGui::SetCursorPos({start.x, start.y + height});
        ImGui::Dummy({0.f, 14.f});
        ImGui::PopID();
    }

    // ---------- tabs ----------

    // The host's on/off value for a key (see kFlags in src/Hacks.hpp).
    bool* flag(char const* key) {
        return s_ui && s_ui->flag ? s_ui->flag(key) : nullptr;
    }

    // Small muted heading that groups the rows under it. Hidden while
    // searching, since the groups get split up.
    void section(char const* name) {
        if (s_search[0]) return;
        ImGui::Dummy({0.f, 2.f});
        ImGui::PushFont(s_bold, 14.f);
        ImGui::PushStyleColor(ImGuiCol_Text, accentVec(0.85f));
        ImGui::TextUnformatted(name);
        ImGui::PopStyleColor();
        ImGui::PopFont();
        ImGui::Dummy({0.f, 4.f});
    }

    constexpr float kSliderLabelWidth = 96.f;
    constexpr float kSliderValueWidth = 64.f;

    // A slider's muted label, leaving the cursor where the slider goes. Long
    // labels push the slider over rather than running into it.
    void sliderLabel(char const* label) {
        // SameLine() measures from the window's edge, so add where the row starts.
        float startX = ImGui::GetCursorPosX();
        fieldLabel(label);
        ImGui::SameLine(startX + std::max(kSliderLabelWidth, ImGui::CalcTextSize(label).x + 14.f));
    }

    // Slider `width` wide, with its value printed to the right of the track
    // instead of on it, where the grab would cover it. Values snap to the
    // decimals `format` shows, like a normal ImGui slider.
    bool slider(char const* id, float* value, float min, float max, char const* format, float width) {
        int decimals = 0;
        if (char const* dot = std::strchr(format, '.')) decimals = std::max(0, std::atoi(dot + 1));
        ImGui::SetNextItemWidth(std::max(40.f, width - kSliderValueWidth - ImGui::GetStyle().ItemSpacing.x));
        bool changedNow = ImGui::SliderFloat(id, value, min, max, "",
            ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput | ImGuiSliderFlags_NoRoundToFormat);
        if (changedNow) {
            float step = std::pow(10.f, static_cast<float>(-decimals));
            *value = std::clamp(std::round(*value / step) * step, min, max);
        }
        char text[32];
        std::snprintf(text, sizeof(text), format, *value);
        ImGui::SameLine();
        float textW = ImGui::CalcTextSize(text).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, kSliderValueWidth - textW));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(text);
        return changedNow;
    }

    // A muted label, then a slider filling the rest of the row.
    bool sliderRow(char const* label, char const* id, float* value, float min, float max, char const* format, bool enabled) {
        if (!matches(label)) return false;
        ImGui::BeginDisabled(!enabled);
        ImGui::AlignTextToFramePadding();
        sliderLabel(label);
        bool changedNow = slider(id, value, min, max, format, ImGui::GetContentRegionAvail().x);
        ImGui::EndDisabled();
        ImGui::Dummy({0.f, 8.f});
        return changedNow;
    }

    // The host's number value for a key (see FB_VALUES in src/Hacks.hpp).
    float* val(char const* key) {
        return s_ui && s_ui->value ? s_ui->value(key) : nullptr;
    }

    // A slider under a switch, greyed out while the switch is off.
    void valueSlider(bool* on, char const* label, char const* key, float min, float max, char const* format) {
        float* v = val(key);
        if (!on || !v) return;
        ImGui::PushID(key);
        if (sliderRow(label, "##value", v, min, max, format, *on)) changed();
        ImGui::PopID();
    }

    void drawUniversal() {
        bool* speedhack = flag("speedhack");
        section("Game speed");
        option("Speedhack", speedhack, "Speeds up or slows down the whole game.");
        if (speedhack && matches("Speed")) {
            ImGui::BeginDisabled(!*speedhack);
            ImGui::AlignTextToFramePadding();
            sliderLabel("Speed");
            float reset = 70.f;
            if (slider("##speed", s_ui->speed, 0.1f, 5.f, "%.2fx", ImGui::GetContentRegionAvail().x - reset - 10.f)) {
                changed();
            }
            ImGui::SameLine();
            if (ImGui::Button("Reset", {reset, 0.f})) {
                *s_ui->speed = 1.f;
                changed();
            }
            ImGui::EndDisabled();
            ImGui::Dummy({0.f, 8.f});
        }
        option("Sync Music with Speed", flag("audio-sync"), "The song speeds up and slows down with the speedhack.");

        section("Frame rate");
        bool* fpsUnlock = flag("fps-unlock");
        option("Unlock FPS", fpsUnlock, "Runs the game at your own frame cap instead of GD's.");
        if (fpsUnlock && s_ui->fpsCap &&
            sliderRow("FPS cap", "##fpscap", s_ui->fpsCap, 30.f, 480.f, "%.0f fps", *fpsUnlock)) {
            changed();
        }

        section("Audio");
        bool* pitch = flag("pitch-shift");
        option("Pitch Shift", pitch, "Raises or lowers the pitch of the music.");
        valueSlider(pitch, "Pitch", "pitch", 0.5f, 2.f, "%.2fx");

        section("Game");
        option("No Transitions", flag("no-transitions"), "Menus switch instantly instead of fading.");
        option("Keep Running in Background", flag("run-in-background"), "The game keeps going when you click another window.");
        option("Lock Cursor", flag("lock-cursor"), "Keeps the mouse in the middle of the window while you play.");
        option("No Short Numbers", flag("no-short-numbers"), "Shows 12345 instead of 12.3K on stats and downloads.");
        option("Transparent Lists", flag("transparent-lists"), "Removes the brown background behind level and comment lists.");

        section("Progress");
        option("Safe Mode", flag("safe-mode"), "Stops progress and completions from saving while a cheat is on.");
    }

    void drawVisual() {
        section("Overlays");
        option("Shadow Mode", flag("shadow-mode"), "Everything solid turns pure black on a gray world, and only objects you can touch are shown. Restart the level after turning it on.");
        option("Show Hitboxes", flag("hitboxes"), "Shows hitboxes outside of practice mode.");
        option("Hitboxes on Death", flag("hitboxes-on-death"), "Shows hitboxes only after you die, to see what hit you.");
        option("Hitborders", flag("hitborders"), "Shrinks your hitbox to a dot and grows every other hitbox to match, so you see the real gaps. Red kills, blue is solid, green is orbs, pads and portals.");
        option("Show FPS", flag("show-fps"), "Shows an FPS counter in the top left corner.");
        option("Accurate Percentage", flag("accurate-percent"), "Shows the percentage with two decimals.");

        section("Effects");
        option("No Death Effect", flag("no-death-effect"), "No explosion when you die.");
        option("No Respawn Blink", flag("no-respawn-blink"), "The player doesn't flash when it respawns.");
        option("No Camera Shake", flag("no-shake"), "Shake triggers don't move the camera.");
        option("No Mirror Portals", flag("no-mirror"), "Mirror portals don't flip the screen.");
        option("Instant Mirror", flag("instant-mirror"), "Mirror portals flip the screen with no animation.");
        option("No Object Glow", flag("no-glow"), "Removes the glow around blocks. Applies when a level loads.");
        option("No Particles", flag("no-particles"), "Stops levels from spawning particle effects.");
        option("No Portal Lightning", flag("no-portal-lightning"), "No lightning flash when you go through a portal.");
        option("No Shaders", flag("no-shaders"), "Turns off shader triggers like blur, glitch and shockwave.");
        option("Hide Level Complete Effects", flag("hide-complete-vfx"), "No circles and light beams when you beat a level.");

        section("Level interface");
        option("Hide Attempts", flag("hide-attempts"), "Hides the attempt counter.");
        option("Hide Progress Bar", flag("hide-progress"), "Hides the progress bar and percentage.");
        option("Hide Pause Button", flag("hide-pause-button"), "Hides the pause button in the corner.");
        option("Hide Pause Menu", flag("hide-pause-menu"), "The game still pauses, but the menu is invisible.");
        option("Hide Player", flag("hide-player"), "Makes your icon invisible.");
        option("No New Best Popup", flag("no-new-best"), "Skips the new best message after a run.");
    }

    void drawPlayer() {
        section("Cheats");
        option("Noclip", flag("noclip"), "You can't die.");
        option("Jump Hack", flag("jump-hack"), "Jump again in mid-air.");
        bool* clicker = flag("autoclicker");
        option("Autoclicker", clicker, "Presses and releases jump on its own.");
        valueSlider(clicker, "Interval", "click-interval", 1.f, 30.f, "%.0f ticks");

        section("Dying");
        bool* autoKill = flag("auto-kill");
        option("Auto Kill", autoKill, "Kills you once the run reaches a percentage.");
        valueSlider(autoKill, "Kill at", "auto-kill-percent", 0.f, 100.f, "%.1f%%");
        bool* respawn = flag("respawn-delay");
        option("Respawn Delay", respawn, "Sets how long you wait before respawning.");
        valueSlider(respawn, "Delay", "respawn-time", 0.f, 2.f, "%.2f s");
        option("Mute Level Audio on Death", flag("mute-on-death"), "The music and level sounds stop when you die.");
        option("Mute Reward Sounds on Death", flag("mute-reward-sfx"), "No coin or key sounds while you're dead.");

        section("Trails and effects");
        option("No Trail", flag("no-trail"), "Turns off the trail behind your icon.");
        option("Always Show Trail", flag("always-trail"), "The trail stays on all the time, not just after orbs and pads.");
        option("Rainbow Wave Trail", flag("rainbow-wave"), "The wave trail cycles through colors.");
        option("Solid Wave Trail", flag("solid-wave"), "The wave trail is solid instead of see-through.");
        option("No Ghost Trail", flag("no-ghost-trail"), "Ghost trail triggers don't leave copies of your icon.");
        option("No Spider Dash", flag("no-spider-dash"), "No streak when the spider teleports.");
        option("No Robot Fire", flag("no-robot-fire"), "No flames under the robot when it jumps.");
        option("No Vehicle Particles", flag("no-vehicle-particles"), "No particles from the ship, UFO, wave, swing and landing.");
        option("No Platformer Squish", flag("no-platformer-squish"), "Your icon doesn't stretch when jumping in platformer.");
        option("No Hide Trigger", flag("no-hide-trigger"), "Levels can't make your icon invisible.");
    }

    void drawLevel() {
        section("Practice");
        option("Auto Practice Mode", flag("auto-practice"), "Levels start in practice mode.");
        option("0% Practice Completion", flag("zero-percent-practice"), "A practice run from the start counts as a real completion.");
        option("Practice Coins", flag("practice-coins"), "You can collect coins in practice mode.");
        option("Pause During Complete", flag("pause-during-complete"), "You can pause while the level complete animation plays.");

        section("Physics");
        option("Force Platformer", flag("force-platformer"), "Play any level in platformer mode.");
        option("Legacy Reverse Physics", flag("legacy-reverse"), "Brings back the old reverse gravity bug.");
        option("Stop Triggers on Death", flag("stop-triggers-on-death"), "The level freezes when you die.");

        section("Level");
        option("Freeze Attempts", flag("freeze-attempts"), "Your attempt count doesn't go up.");
        option("Mute Level Sound Effects", flag("mute-level-sfx"), "Sound triggers in levels don't play.");
        option("Auto Low Detail Mode", flag("auto-ldm"), "Low detail mode is on when you open a level.");
        option("Auto Song Download", flag("auto-song-download"), "Downloads the song as soon as you open a level.");
    }

    void drawBypass() {
        section("Unlocks");
        option("Unlock All Icons", flag("unlock-icons"), "Every icon and color can be picked in your icon kit.");
        option("Practice Music Sync", flag("practice-music"), "Plays the real song in practice mode, synced to where you are.");
        option("Music Customizer", flag("music-unlocker"), "Unlocks the shop item for picking menu music.");
        option("Unlock Shops", flag("unlock-shops"), "Every shop is open, even before you find it.");
        option("Unlock Vaults", flag("unlock-vaults"), "Opens the vaults and the chamber of time without their requirements.");
        option("Unlock Main Levels", flag("unlock-main-levels"), "Main levels that need coins are open.");

        section("Text and menus");
        option("Character Filter Bypass", flag("char-filter"), "Type any character into any text box.");
        option("Character Limit Bypass", flag("char-limit"), "Text boxes have no length limit.");
        option("Comment History Bypass", flag("comment-history"), "See anyone's comment history, even when it's hidden.");
        option("Allow Low Volume", flag("allow-low-volume"), "Volume sliders go all the way down without cutting to 0.");

        section("Gameplay");
        option("Pause Buffering", flag("pause-buffering"), "You can pause again right after unpausing.");
        option("Checkpoint Limit Bypass", flag("checkpoint-limit"), "Keeps every checkpoint in practice, not just the last 50.");
    }

    void drawCreator() {
        section("Levels");
        option("Copy Any Level", flag("copy-hack"), "Copy online levels that aren't copyable.");
        option("Verify Bypass", flag("verify-hack"), "Upload your levels without verifying them.");
        option("No (C) Mark", flag("no-copy-mark"), "Copied levels upload without the copy mark.");
        option("Level Edit", flag("level-edit"), "Open any level in the editor from the pause menu.");
        option("Reset Percent on Save", flag("reset-percent-on-save"), "Saving your level sets its best back to 0%.");

        section("Editor");
        option("Custom Object Bypass", flag("custom-object-bypass"), "Save custom objects with more than 1000 objects.");
        option("Default Song Bypass", flag("default-song-bypass"), "Pick any built-in song number, even hidden ones.");
        option("Free Scroll", flag("free-scroll"), "Scroll the editor anywhere, with no edge limits.");
        option("Hide Triggers on Playtest", flag("hide-triggers"), "Triggers disappear while you playtest.");
        option("Hide Editor UI", flag("hide-editor-ui"), "Hides the editor's buttons and toolbars.");
        option("Smooth Editor Trail", flag("smooth-trail"), "The playtest trail updates every frame.");
    }

    // Row of equal-width buttons with one picked; returns the clicked index or -1.
    int segmented(char const* id, char const* const* labels, int count, int selected, bool const* enabled) {
        ImGui::PushID(id);
        float spacing = 6.f;
        float w = (ImGui::GetContentRegionAvail().x - spacing * (count - 1)) / count;
        int clicked = -1;
        for (int i = 0; i < count; ++i) {
            if (i) ImGui::SameLine(0.f, spacing);
            bool on = i == selected;
            ImGui::BeginDisabled(enabled && !enabled[i]);
            ImGui::PushStyleColor(ImGuiCol_Button, on ? accentVec(0.28f) : rgb(255, 255, 255, 0.07f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? accentVec(0.36f) : rgb(255, 255, 255, 0.12f));
            ImGui::PushStyleColor(ImGuiCol_Text, on ? kText : mix(kMuted, kText, 0.5f));
            ImGui::PushFont(on ? s_bold : s_font, 0.f);
            if (ImGui::Button(labels[i], {w, 30.f})) clicked = i;
            if (on) {
                ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
                ImGui::GetWindowDrawList()->AddRect(a, b, iceU32(0.55f), ImGui::GetStyle().FrameRounding);
            }
            ImGui::PopFont();
            ImGui::PopStyleColor(3);
            ImGui::EndDisabled();
        }
        ImGui::PopID();
        return clicked;
    }

    void mutedWrapped(char const* text) {
        ImGui::PushFont(nullptr, 14.f);
        ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }

    void drawMacro() {
        auto const* m = s_ui->macro;
        if (!m || !m->state || !m->setState) {
            mutedWrapped("Macros aren't available here.");
            return;
        }
        int state = m->state();
        int count = m->inputCount ? m->inputCount() : 0;
        char line[160];

        if (matches("Record and play")) {
            section("Record and play");
            char const* modes[] = {"Off", "Record", "Play"};
            bool enabled[] = {true, true, count > 0};
            int pick = segmented("##mode", modes, 3, state, enabled);
            if (pick >= 0 && pick != state) m->setState(pick);
            ImGui::Dummy({0.f, 2.f});
            if (state == 1) {
                std::snprintf(line, sizeof(line),
                    "Recording: %d input%s. Restart the level to record from the start. "
                    "Dying at a checkpoint drops what came after it.", count, count == 1 ? "" : "s");
            }
            else if (state == 2) {
                int done = m->playIndex ? m->playIndex() : 0;
                std::snprintf(line, sizeof(line),
                    "Playing: %d of %d inputs. Your own clicks are ignored until you turn this off. "
                    "Counts as a cheat for Safe Mode.", done, count);
            }
            else {
                std::snprintf(line, sizeof(line), "Off. Your clicks work as normal.");
            }
            mutedWrapped(line);
            ImGui::Dummy({0.f, 10.f});
        }

        static char name[64] = "";
        if (matches("Current macro")) {
            section("Current macro");
            char const* level = m->levelName ? m->levelName() : nullptr;
            if (count == 0) std::snprintf(line, sizeof(line), "Empty. Pick Record and play a level.");
            else if (level && *level) std::snprintf(line, sizeof(line), "%d inputs, made on %s.", count, level);
            else std::snprintf(line, sizeof(line), "%d inputs.", count);
            ImGui::TextUnformatted(line);
            ImGui::Dummy({0.f, 4.f});

            float buttons = 70.f + 70.f + 2.f * ImGui::GetStyle().ItemSpacing.x;
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - buttons);
            ImGui::InputTextWithHint("##name", "Macro name", name, sizeof(name));
            ImGui::SameLine();
            ImGui::BeginDisabled(count == 0 || !name[0] || !m->save);
            if (ImGui::Button("Save", {70.f, 0.f})) m->save(name);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(count == 0 || state == 2 || !m->clear);
            if (ImGui::Button("Clear", {70.f, 0.f})) m->clear();
            ImGui::EndDisabled();
            ImGui::Dummy({0.f, 10.f});
        }

        if (matches("Saved macros")) {
            section("Saved macros");
            // Which row's Delete was clicked once and is waiting for a second click.
            static int confirm = -1;
            int files = m->fileCount ? m->fileCount() : 0;
            if (files == 0) mutedWrapped("No .frm files yet.");
            for (int i = 0; i < files; ++i) {
                char const* file = m->fileName(i);
                ImGui::PushID(i);
                float right = 70.f + 80.f + ImGui::GetStyle().ItemSpacing.x;
                ImVec2 start = ImGui::GetCursorPos();
                float width = ImGui::GetContentRegionAvail().x;
                ImGui::AlignTextToFramePadding();
                ImGui::PushClipRect(ImGui::GetCursorScreenPos(),
                    ImGui::GetCursorScreenPos() + ImVec2(width - right - 8.f, 40.f), true);
                ImGui::Text("%s.frm", file);
                ImGui::PopClipRect();
                ImGui::SameLine();
                ImGui::SetCursorPos({start.x + width - right, start.y});
                if (ImGui::Button("Load", {70.f, 0.f}) && m->load) {
                    if (m->load(file)) std::snprintf(name, sizeof(name), "%s", file);
                    confirm = -1;
                }
                ImGui::SameLine();
                bool asking = confirm == i;
                bool removed = false;
                if (asking) ImGui::PushStyleColor(ImGuiCol_Button, rgb(255, 110, 130, 0.35f));
                if (ImGui::Button(asking ? "Sure?" : "Delete", {80.f, 0.f})) {
                    if (asking && m->remove) {
                        m->remove(file); // the list changes under us: stop here this frame
                        removed = true;
                        confirm = -1;
                    }
                    else confirm = i;
                }
                if (asking) ImGui::PopStyleColor();
                ImGui::PopID();
                if (removed) break;
            }
            ImGui::Dummy({0.f, 4.f});
            if (m->openFolder) {
                if (ImGui::Button("Open folder")) m->openFolder();
                ImGui::SameLine();
            }
            if (m->refresh && ImGui::Button("Refresh")) {
                m->refresh();
                confirm = -1;
            }
            char const* msg = m->message ? m->message() : nullptr;
            if (msg && *msg) {
                ImGui::Dummy({0.f, 2.f});
                mutedWrapped(msg);
            }
        }
    }

    // Round color swatch; returns true when clicked.
    bool swatch(char const* id, ImVec4 color, bool selected) {
        float r = 11.f;
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool clicked = ImGui::InvisibleButton(id, {r * 2.f, r * 2.f});
        float hover = approach(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 18.f);
        auto* dl = ImGui::GetWindowDrawList();
        ImVec2 c = p + ImVec2(r, r);
        dl->AddCircleFilled(c, r - 2.f + hover, ImGui::GetColorU32(color), 24);
        if (selected) dl->AddCircle(c, r + 1.5f, col(255, 255, 255, 0.85f), 24, 1.5f);
        return clicked;
    }

    void drawMenuTab() {
        option("Animations", flag("animations"), "Smooth hover, switch and tab animations.");

        if (matches("Accent color")) {
            fieldLabel("Accent color");
            struct Preset { char const* name; float r, g, b; };
            static Preset const presets[] = {
                {"Ice", 143 / 255.f, 227 / 255.f, 1.f},
                {"Mint", 130 / 255.f, 240 / 255.f, 190 / 255.f},
                {"Lilac", 196 / 255.f, 170 / 255.f, 1.f},
                {"Rose", 1.f, 150 / 255.f, 190 / 255.f},
                {"Amber", 1.f, 200 / 255.f, 110 / 255.f},
            };
            float* a = s_ui->accent;
            for (auto const& preset : presets) {
                bool selected = std::abs(a[0] - preset.r) + std::abs(a[1] - preset.g) + std::abs(a[2] - preset.b) < 0.01f;
                if (swatch(preset.name, {preset.r, preset.g, preset.b, 1.f}, selected)) {
                    a[0] = preset.r; a[1] = preset.g; a[2] = preset.b;
                    changed();
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", preset.name);
                ImGui::SameLine(0.f, 8.f);
            }
            // Any other color.
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 11.f);
            if (ImGui::ColorEdit3("##accent", a, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_PickerHueWheel)) {
                changed();
            }
            ImGui::PopStyleVar();
            ImGui::Dummy({0.f, 10.f});
        }

        float percent = *s_ui->glassOpacity * 100.f;
        if (sliderRow("Glass opacity", "##glass", &percent, 30.f, 95.f, "%.0f%%", true)) {
            *s_ui->glassOpacity = percent / 100.f;
            changed();
        }

        if (!s_search[0]) {
            if (ImGui::Button("Reset look")) {
                s_ui->accent[0] = kIce.x; s_ui->accent[1] = kIce.y; s_ui->accent[2] = kIce.z;
                *s_ui->glassOpacity = 0.62f;
                if (auto anim = flag("animations")) *anim = true;
                changed();
            }
            ImGui::Dummy({0.f, 14.f});

            // About
            ImGui::PushFont(s_bold, 15.f);
            ImGui::TextUnformatted("About");
            ImGui::PopFont();
            ImGui::PushFont(nullptr, 14.f);
            ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
            ImGui::PushTextWrapPos(0.f); // wrap at the panel's edge
            ImGui::Text("%s %s", s_ui->title ? s_ui->title : "Frostbyte Menu", s_ui->version ? s_ui->version : "");
            ImGui::TextUnformatted("Open or close it with Insert. Change the key in the mod's settings.");
            ImGui::TextUnformatted("Made with AI assistance.");
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
            ImGui::PopFont();
        }
    }

    struct Tab {
        char const* name;
        void (*draw)();
    };

    Tab const kTabs[] = {
        {"Universal", drawUniversal},
        {"Visual", drawVisual},
        {"Player", drawPlayer},
        {"Level", drawLevel},
        {"Bypass", drawBypass},
        {"Creator", drawCreator},
        {"Macro", drawMacro},
        {"Menu", drawMenuTab},
    };
    constexpr int kTabCount = sizeof(kTabs) / sizeof(kTabs[0]);

    void drawTabButton(int index) {
        auto& tab = kTabs[index];
        bool selected = s_currentTab == index;
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImVec2 size = {ImGui::GetContentRegionAvail().x, 34.f};

        if (ImGui::InvisibleButton(tab.name, size)) {
            s_currentTab = index;
            if (s_ui->onTabChange) s_ui->onTabChange(index);
        }
        float hover = approach(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 18.f);

        auto* dl = ImGui::GetWindowDrawList();
        if (hover > 0.01f && !selected) {
            // Hover: gray fill fades in, a lighter gray outline on top, and
            // the box grows slightly out from its resting size.
            float grow = 2.f * (1.f - hover);
            ImVec2 hMin = p + ImVec2(grow, grow);
            ImVec2 hMax = p + size - ImVec2(grow, grow);
            dl->AddRectFilled(hMin, hMax, col(120, 122, 130, 0.22f * hover), kTabRounding);
            dl->AddRect(hMin, hMax, col(200, 202, 210, 0.55f * hover), kTabRounding, 0, 1.f);
        }
        if (selected) {
            // Ice glow: a few soft layers, then the pill and its indicator.
            for (int i = 3; i >= 1; --i) {
                dl->AddRect(p - ImVec2(i, i), p + size + ImVec2(i, i), iceU32(0.06f * (4 - i)), kTabRounding + i, 0, 1.5f);
            }
            dl->AddRectFilled(p, p + size, iceU32(0.14f), kTabRounding);
            dl->AddRect(p, p + size, iceU32(0.40f), kTabRounding, 0, 1.f);
            dl->AddRectFilled({p.x + 8.f, p.y + 11.f}, {p.x + 11.f, p.y + size.y - 11.f}, iceU32(1.f), 2.f);
        }
        ImGui::PushFont(selected ? s_bold : s_font, 0.f);
        float textH = ImGui::GetFontSize();
        float shift = selected ? 0.f : 4.f * hover;
        dl->AddText({p.x + 22.f + shift, p.y + (size.y - textH) / 2.f},
            ImGui::GetColorU32(selected ? kText : mix(kMuted, kText, hover)), tab.name);
        ImGui::PopFont();
    }

    bool closeButton(ImVec2 center) {
        float r = 11.f;
        ImGui::SetCursorScreenPos(center - ImVec2(r, r));
        bool clicked = ImGui::InvisibleButton("##close", {r * 2.f, r * 2.f});
        float hover = approach(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 18.f);
        auto* dl = ImGui::GetWindowDrawList();
        dl->AddCircleFilled(center, r, col(255, 255, 255, 0.06f + 0.10f * hover));
        float x = 4.f;
        auto line = ImGui::GetColorU32(mix(kMuted, kText, hover));
        dl->AddLine(center - ImVec2(x, x), center + ImVec2(x, x), line, 1.6f);
        dl->AddLine(center + ImVec2(-x, x), center + ImVec2(x, -x), line, 1.6f);
        return clicked;
    }

    // Logo: an ice crystal. A diamond outline around a two-tone gem, with a
    // soft glow behind it. Matches logo.png in the mod's root folder.
    void drawLogo(ImDrawList* dl, ImVec2 c, float r) {
        for (int i = 3; i >= 1; --i) {
            dl->AddCircleFilled(c, r * (0.55f + 0.22f * i), iceU32(0.05f), 32);
        }
        ImVec2 outer[] = {{c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}};
        dl->AddPolyline(outer, 4, iceU32(0.95f), ImDrawFlags_Closed, 2.f);

        float g = r * 0.5f;
        ImVec2 top[] = {{c.x - g, c.y}, {c.x, c.y - g}, {c.x + g, c.y}};
        ImVec2 bottom[] = {{c.x + g, c.y}, {c.x, c.y + g}, {c.x - g, c.y}};
        dl->AddConvexPolyFilled(top, 3, col(225, 247, 255));
        dl->AddConvexPolyFilled(bottom, 3, iceU32(1.f));
    }

    // ---------- window ----------

    void drawMenu() {
        auto& io = ImGui::GetIO();
        // Controls follow the chosen accent.
        auto* colors = ImGui::GetStyle().Colors;
        colors[ImGuiCol_SliderGrab] = accentVec();
        colors[ImGuiCol_SliderGrabActive] = mix(accentVec(), rgb(255, 255, 255), 0.4f);
        colors[ImGuiCol_ButtonActive] = accentVec(0.35f);
        colors[ImGuiCol_CheckMark] = accentVec();
        ImGui::SetNextWindowSize({660.f, 500.f}, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(io.DisplaySize / 2.f, ImGuiCond_FirstUseEver, {0.5f, 0.5f});
        ImGui::SetNextWindowSizeConstraints({480.f, 300.f}, {FLT_MAX, FLT_MAX});

        bool close = false;
        auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar;
        if (ImGui::Begin("Frostbyte Menu", nullptr, flags)) {
            auto* dl = ImGui::GetWindowDrawList();
            ImVec2 wMin = ImGui::GetWindowPos();
            ImVec2 wMax = wMin + ImGui::GetWindowSize();

            // Glass: blurred game, night tint, frosted edge.
            drawBlur(dl, wMin, wMax, kWindowRounding);
            dl->AddRectFilled(wMin, wMax, glassTint(), kWindowRounding);
            // Header: black bar across the top, under the frosted rim.
            ImVec2 barMax = {wMax.x, wMin.y + kHeaderHeight};
            dl->AddRectFilled(wMin, barMax, col(0, 0, 0, 0.88f), kWindowRounding, ImDrawFlags_RoundCornersTop);
            dl->AddLine({wMin.x, barMax.y - 0.5f}, {wMax.x, barMax.y - 0.5f}, col(255, 255, 255, 0.10f), 1.f);
            drawFrost(dl, wMin, wMax, kWindowRounding, true);

            ImGui::PushFont(s_bold, 21.f);
            float titleH = ImGui::GetFontSize();
            drawLogo(dl, {wMin.x + 32.f, wMin.y + kHeaderHeight / 2.f}, 11.f);
            ImGui::SetCursorPos({54.f, (kHeaderHeight - titleH) / 2.f - 1.f});
            ImGui::TextUnformatted(s_ui->title ? s_ui->title : "Frostbyte Menu");
            ImGui::PopFont();
            close = closeButton({wMax.x - kHeaderHeight / 2.f, wMin.y + kHeaderHeight / 2.f});

            // Header readouts, right to left: how many hacks are on, then FPS.
            {
                int active = s_ui->activeCount ? s_ui->activeCount() : 0;
                char chip[32], fps[32];
                std::snprintf(chip, sizeof(chip), active == 1 ? "1 hack on" : "%d hacks on", active);
                std::snprintf(fps, sizeof(fps), "%.0f fps", io.Framerate);
                ImGui::PushFont(s_bold, 13.f);
                ImVec2 chipSize = ImGui::CalcTextSize(chip) + ImVec2(20.f, 8.f);
                float midY = wMin.y + kHeaderHeight / 2.f;
                ImVec2 chipMin = {wMax.x - kHeaderHeight - 8.f - chipSize.x, midY - chipSize.y / 2.f};
                ImU32 chipCol = active ? iceU32(0.16f) : col(255, 255, 255, 0.06f);
                dl->AddRectFilled(chipMin, chipMin + chipSize, chipCol, chipSize.y / 2.f);
                dl->AddRect(chipMin, chipMin + chipSize, active ? iceU32(0.45f) : col(255, 255, 255, 0.12f), chipSize.y / 2.f);
                dl->AddText(chipMin + ImVec2(10.f, 4.f), active ? iceU32(1.f) : ImGui::GetColorU32(kMuted), chip);
                ImGui::PopFont();
                ImGui::PushFont(nullptr, 14.f);
                ImVec2 fpsSize = ImGui::CalcTextSize(fps);
                dl->AddText({chipMin.x - 12.f - fpsSize.x, midY - fpsSize.y / 2.f}, ImGui::GetColorU32(kMuted), fps);
                ImGui::PopFont();
            }
            ImGui::SetCursorPos({ImGui::GetStyle().WindowPadding.x, kHeaderHeight + 14.f});

            // Sidebar
            // Padding inside the sidebar leaves room for the tab outlines and
            // glow, so they aren't clipped at the sidebar's edges.
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {5.f, 5.f});
            ImGui::BeginChild("##tabs", {150.f, 0.f}, ImGuiChildFlags_AlwaysUseWindowPadding);
            for (int i = 0; i < kTabCount; ++i) {
                drawTabButton(i);
            }
            // AI disclaimer, pinned to the bottom of the sidebar.
            {
                ImGui::PushFont(nullptr, 13.f);
                char const* note = "Made with AI assistance.";
                float wrap = ImGui::GetContentRegionAvail().x - 8.f;
                float h = ImGui::CalcTextSize(note, nullptr, false, wrap).y;
                float y = ImGui::GetWindowHeight() - h - 8.f;
                if (y > ImGui::GetCursorPosY()) ImGui::SetCursorPosY(y);
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 6.f);
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrap);
                ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
                ImGui::TextUnformatted(note);
                ImGui::PopStyleColor();
                ImGui::PopTextWrapPos();
                ImGui::PopFont();
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();

            ImGui::SameLine(0.f, 14.f);

            // Content panel
            ImVec2 pMin = ImGui::GetCursorScreenPos();
            ImVec2 pSize = ImGui::GetContentRegionAvail();
            dl->AddRectFilled(pMin, pMin + pSize, panelTint(), kPanelRounding);
            drawFrost(dl, pMin, pMin + pSize, kPanelRounding, false);

            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {20.f, 18.f});
            ImGui::BeginChild("##content", pSize, ImGuiChildFlags_AlwaysUseWindowPadding);
            ImGui::PushFont(s_bold, 19.f);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(kTabs[s_currentTab].name);
            ImGui::PopFont();

            // Search box, right-aligned on the title row.
            ImGui::SameLine();
            float searchW = 170.f;
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - searchW);
            ImGui::SetNextItemWidth(searchW);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 14.f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {12.f, 5.f});
            ImGui::InputTextWithHint("##search", "Search this tab", s_search, sizeof(s_search));
            ImGui::PopStyleVar(2);

            ImGui::Dummy({0.f, 8.f});
            s_matches = 0;
            kTabs[s_currentTab].draw();
            if (s_search[0] && s_matches == 0) {
                ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
                ImGui::Text("Nothing in %s matches \"%s\".", kTabs[s_currentTab].name, s_search);
                ImGui::PopStyleColor();
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
        }
        ImGui::End();

        if (close && s_ui->onClose) {
            s_ui->onClose();
        }
    }
}

void ui::loadFonts() { ::loadFonts(); }
void ui::applyStyle() { ::applyStyle(); }
int ui::tabCount() { return kTabCount; }
void ui::setTab(int index) { s_currentTab = std::clamp(index, 0, kTabCount - 1); }

void ui::draw(Host const& host) {
    s_ui = &host;
    drawMenu();
    s_ui = nullptr;
}
