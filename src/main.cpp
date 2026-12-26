#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <asp/fs/std.hpp>
#include <fstream>

using namespace geode::prelude;

struct Input { int tick; bool down; int button; bool p1; };

static std::vector<Input> current, last, playing;
static size_t nextInput = 0;
static int tick = 0;
static bool replaying = false, injecting = false, oldTestMode = false;

static void notify(char const* text) {
    Notification::create(text)->show();
}

static std::filesystem::path replayPath(PlayLayer* pl) {
    return (Mod::get()->getSaveDir() / fmt::format("nivel-{}.txt", pl->m_level->m_levelID.value())).toStdPath().unwrapOrDefault();
}

static void startReplay(PlayLayer* pl, std::vector<Input> inputs) {
    if (pl->m_isPracticeMode) return notify("Sal del modo practica");
    if (inputs.empty()) return notify("No hay repeticion");
    if (!replaying) oldTestMode = pl->m_isTestMode;
    playing = std::move(inputs);
    replaying = true;
    pl->m_isTestMode = true; // no guarda progreso durante la repeticion
    pl->resetLevel();
    notify("Reproduciendo");
}

static void stopReplay(PlayLayer* pl) {
    replaying = false;
    current.clear();
    pl->resetLevel();
    pl->m_isTestMode = oldTestMode;
    current.clear();
    notify("Repeticion detenida");
}

class $modify(GJBaseGameLayer) {
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (PlayLayer::get()) {
            tick = m_gameState.m_currentProgress;
            while (replaying && nextInput < playing.size() && playing[nextInput].tick <= tick) {
                auto in = playing[nextInput++];
                injecting = true;
                this->handleButton(in.down, in.button, in.p1);
                injecting = false;
            }
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (PlayLayer::get()) {
            if (replaying && !injecting) return; // ignora tus clicks
            if (!replaying && !m_isPracticeMode) current.push_back({tick, down, button, isPlayer1});
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

class $modify(PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        current.clear();
        last.clear();
        replaying = false;
        return PlayLayer::init(level, dontCreateObjects);
    }

    void resetLevel() {
        if (!replaying && !current.empty()) last = current;
        PlayLayer::resetLevel();
        current.clear();
        nextInput = 0;
        tick = 0;
    }

    void onQuit() {
        replaying = false;
        PlayLayer::onQuit();
    }
};

$on_mod(Loaded) {
    listenForKeybindSettingPresses("tecla-repetir", [](Keybind const&, bool down, bool repeat, double) {
        auto pl = PlayLayer::get();
        if (!pl || !down || repeat) return;
        if (replaying) stopReplay(pl);
        else startReplay(pl, last);
    });

    listenForKeybindSettingPresses("tecla-guardar", [](Keybind const&, bool down, bool repeat, double) {
        auto pl = PlayLayer::get();
        if (!pl || !down || repeat) return;
        if (last.empty()) return notify("No hay repeticion");
        std::ofstream file(replayPath(pl));
        for (auto& i : last) file << i.tick << ' ' << i.down << ' ' << i.button << ' ' << i.p1 << '\n';
        file.close();
        notify(file ? "Guardada" : "Error al guardar");
    });

    listenForKeybindSettingPresses("tecla-cargar", [](Keybind const&, bool down, bool repeat, double) {
        auto pl = PlayLayer::get();
        if (!pl || !down || repeat) return;
        std::ifstream file(replayPath(pl));
        std::vector<Input> loaded;
        Input i;
        while (file >> i.tick >> i.down >> i.button >> i.p1) loaded.push_back(i);
        startReplay(pl, loaded);
    });
}
