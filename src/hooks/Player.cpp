#include "../Hacks.hpp"

#include <Geode/modify/CCDrawNode.hpp>
#include <Geode/modify/CCMotionStreak.hpp>
#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/FMODAudioEngine.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/HardStreak.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

// Player hacks: clicking, dying, trails and effects.

// ---- Autoclicker: press and release jump every few physics ticks. ----
class $modify(FBAutoclickBGL, GJBaseGameLayer) {
    struct Fields {
        int timer = 0;
        bool holding = false;
    };

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        auto& f = *m_fields.self();
        if (!hacks::autoclicker || !PlayLayer::get()) {
            if (f.holding) {
                this->handleButton(false, 1, true);
                f.holding = false;
            }
            return;
        }
        int interval = std::max(1, static_cast<int>(hacks::clickInterval));
        if (++f.timer < interval) return;
        f.timer = 0;
        f.holding = !f.holding;
        this->handleButton(f.holding, 1, true);
        if (m_level && m_level->m_twoPlayerMode) this->handleButton(f.holding, 1, false);
    }
};

// ---- Stop triggers on death: freeze the level while you're dead. ----
class $modify(FBStopTriggersBGL, GJBaseGameLayer) {
    void update(float dt) {
        if (hacks::stopTriggersOnDeath && PlayLayer::get() &&
            ((m_player1 && m_player1->m_isDead) || (m_player2 && m_player2->m_isDead))) {
            return;
        }
        GJBaseGameLayer::update(dt);
    }
};

class $modify(FBPlayerPL, PlayLayer) {
    // ---- Respawn delay: your own wait before respawning. ----
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);
        if (!hacks::respawnDelay) return;
        // GD's respawn is an action tagged 0x10; swap in our own timing.
        if (auto* respawn = this->getActionByTag(0x10)) {
            this->stopAction(respawn);
            auto* sequence = CCSequence::create(
                CCDelayTime::create(std::clamp(hacks::respawnTime, 0.f, 10.f)),
                CCCallFunc::create(this, callfunc_selector(PlayLayer::delayedResetLevel)),
                nullptr
            );
            sequence->setTag(0x10);
            this->runAction(sequence);
        }
    }

    // ---- Auto kill: die once the run reaches a percentage. ----
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (!hacks::autoKill || m_isPlatformer || m_hasCompletedLevel || !m_player1 || m_player1->m_isDead) return;
        if (this->getCurrentPercent() >= hacks::autoKillPercent) {
            hacks::forceDeath = true;
            this->destroyPlayer(m_player1, m_player1);
            hacks::forceDeath = false;
        }
    }
};

class $modify(FBPlayerObject, PlayerObject) {
    struct Fields {
        bool hidParticles = false;
    };

    void setParticlesVisible(bool visible) {
        CCParticleSystemQuad* particles[] = {
            m_playerGroundParticles, m_ufoClickParticles, m_dashParticles, m_robotBurstParticles,
            m_trailingParticles, m_shipClickParticles, m_vehicleGroundParticles, m_landParticles0,
            m_landParticles1, m_swingBurstParticles1, m_swingBurstParticles2,
        };
        for (auto* p : particles) {
            if (p) p->setVisible(visible);
        }
    }

    void update(float dt) {
        PlayerObject::update(dt);
        // ---- No vehicle particles ----
        if (hacks::noVehicleParticles) {
            this->setParticlesVisible(false);
            m_fields->hidParticles = true;
        }
        else if (m_fields->hidParticles) {
            this->setParticlesVisible(true);
            m_fields->hidParticles = false;
        }
        // ---- No robot fire ----
        if (hacks::noRobotFire) {
            if (m_robotFire) m_robotFire->setVisible(false);
            if (m_robotBurstParticles) m_robotBurstParticles->setVisible(false);
        }
    }

    // ---- No ghost trail ----
    void toggleGhostEffect(GhostType type) {
        PlayerObject::toggleGhostEffect(hacks::noGhostTrail ? GhostType::Disabled : type);
    }

    // ---- No spider dash effect ----
    void playSpiderDashEffect(CCPoint from, CCPoint to) {
        if (!hacks::noSpiderDash) return PlayerObject::playSpiderDashEffect(from, to);
        bool effects = m_playEffects;
        m_playEffects = false;
        PlayerObject::playSpiderDashEffect(from, to);
        m_playEffects = effects;
    }

    // ---- No platformer jump squish ----
    void animatePlatformerJump(float scale) {
        if (hacks::noPlatformerSquish) return;
        PlayerObject::animatePlatformerJump(scale);
    }

    // ---- Mute level audio on death ----
    void playerDestroyed(bool noEffects) {
        auto* pl = PlayLayer::get();
        if (!hacks::muteOnDeath || !pl || (this != pl->m_player1 && this != pl->m_player2) ||
            (pl->m_isPracticeMode && !pl->m_practiceMusicSync)) {
            return PlayerObject::playerDestroyed(noEffects);
        }
        auto* audio = FMODAudioEngine::get();
        if (pl->m_isPlatformer) audio->pauseAllMusic(true);
        else audio->stopAllMusic(true);
        // Stop sound effects once (not again for player 2), before the death sound plays.
        if (!(this == pl->m_player2 && pl->m_level->m_twoPlayerMode)) audio->stopAllEffects();
        PlayerObject::playerDestroyed(noEffects);
    }
};

// ---- Trails: never resume (No Trail) or never stop (Always Show Trail). ----
#ifdef GEODE_IS_ANDROID
// On Android, CCMotionStreak's resumeStroke and stopStroke are only a couple of
// instructions long. A hook is bigger than that and overwrites the code next
// to them, which crashed the game on startup. So hook the player's own
// start/stop of the trail instead.
class $modify(FBPlayerStreak, PlayerObject) {
    void activateStreak() {
        if (hacks::noTrail) return;
        PlayerObject::activateStreak();
    }
    void deactivateStreak(bool stop) {
        if (hacks::alwaysTrail) return;
        PlayerObject::deactivateStreak(stop);
    }
};
#else
class $modify(FBMotionStreak, CCMotionStreak) {
    void resumeStroke() {
        if (hacks::noTrail) return;
        CCMotionStreak::resumeStroke();
    }
    void stopStroke() {
        if (hacks::alwaysTrail) return;
        CCMotionStreak::stopStroke();
    }
};
#endif

// ---- Rainbow wave trail ----
class $modify(FBHardStreak, HardStreak) {
    void updateStroke(float dt) {
        if (hacks::rainbowWave) {
            static float hue = 0.f;
            hue = std::fmod(hue + dt * 120.f, 360.f);
            // Hue to RGB at full saturation and brightness.
            auto channel = [](float n) {
                float k = std::fmod(n + hue / 60.f, 6.f);
                return static_cast<GLubyte>(255.f * (1.f - std::clamp(std::min(k, 4.f - k), 0.f, 1.f)));
            };
            this->setColor({channel(5.f), channel(3.f), channel(1.f)});
        }
        HardStreak::updateStroke(dt);
    }
};

#ifndef FROSTBYTE_LITE
// ---- Solid wave trail: no see-through blending, no white pulse layer. ----
class $modify(FBDrawNode, CCDrawNode) {
    bool drawPolygon(CCPoint* verts, unsigned int count, ccColor4F const& fill, float border, ccColor4F const& borderColor, BorderAlignment align) {
        if (hacks::solidWave && typeinfo_cast<HardStreak*>(this)) {
            if (fill.r == 1.f && fill.g == 1.f && fill.b == 1.f && fill.a != 1.f) return true;
            this->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
        }
        return CCDrawNode::drawPolygon(verts, count, fill, border, borderColor, align);
    }
};
#endif

// ---- Triggers: hide/show player, level sound effects. ----
class $modify(FBEffectObject, EffectGameObject) {
    void triggerObject(GJBaseGameLayer* layer, int uniqueID, std::vector<int> const* remapKeys) {
        if (auto* pl = PlayLayer::get()) {
            int id = m_objectID;
            if (hacks::noHideTrigger && (id == 1612 || id == 1613)) return;
            if (hacks::muteLevelSfx && (id == 3602 || id == 3603)) return;
            if (hacks::muteOnDeath && pl->m_player1 && pl->m_player1->m_isDead && (id == 3602 || id == 1934)) return;
        }
        EffectGameObject::triggerObject(layer, uniqueID, remapKeys);
    }
};

class $modify(FBOptionsTriggerBGL, GJBaseGameLayer) {
    void processOptionsTrigger(GameOptionsTrigger* options) {
        if (!hacks::noHideTrigger) return GJBaseGameLayer::processOptionsTrigger(options);
        auto hideP1 = options->m_hideP1;
        auto hideP2 = options->m_hideP2;
        options->m_hideP1 = GameOptionsSetting::Disabled;
        options->m_hideP2 = GameOptionsSetting::Disabled;
        GJBaseGameLayer::processOptionsTrigger(options);
        options->m_hideP1 = hideP1;
        options->m_hideP2 = hideP2;
    }
};

// ---- Mute reward sounds while dead (coins, keys, orbs). ----
class $modify(FBAudioEngine, FMODAudioEngine) {
    int playEffect(std::string path, float speed, float p2, float volume) {
        if (hacks::muteRewardSfx) {
            auto* pl = PlayLayer::get();
            if (pl && pl->m_player1 && pl->m_player1->m_isDead && !pl->m_isPaused) {
                std::string_view name = path;
                if (name == "achievement_01.ogg" || name == "magicExplosion.ogg" ||
                    name == "gold02.ogg" || name == "secretKey.ogg") {
                    return 0;
                }
            }
        }
        return FMODAudioEngine::playEffect(path, speed, p2, volume);
    }
};
