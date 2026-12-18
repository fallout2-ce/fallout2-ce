#include "test_agent.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// winsock2.h must precede windows.h, and dbghelp.h needs windows.h. The blank
// lines stop clang-format from sorting these.
#include <winsock2.h>

#include <windows.h>

#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <SDL.h>
#ifdef _WIN32
// Pulls in X11 elsewhere, whose None macro breaks art_defs.h.
#include <SDL_syswm.h>
#endif
#include <lodepng.h>

#include "animation.h"
#include "audio_engine.h"
#include "character_editor.h"
#include "combat.h"
#include "critter.h"
#include "debug.h"
#include "dinput.h"
#include "game.h"
#include "game_dialog.h"
#include "game_mouse.h"
#include "game_movie.h"
#include "game_speed.h"
#include "input.h"
#include "interface.h"
#include "interpreter.h"
#include "item.h"
#include "kb.h"
#include "loadsave.h"
#include "map.h"
#include "object.h"
#include "perk.h"
#include "proto_instance.h"
#include "random.h"
#include "scripts.h"
#include "settings.h"
#include "skill.h"
#include "stat.h"
#include "win32.h"
#include "svga.h"
#include "tile.h"
#include "trait.h"
#include "worldmap.h"

namespace fallout {

static bool gTestAgentMainMenu;
static bool gTestAgentInGame;
// A person is playing: real input is let through.
static bool gTestAgentManual;
// An injected click is running. It owns the mouse, also in manual mode.
static bool gTestAgentClicking;
static bool gTestAgentHidesWindow;
#ifdef _WIN32
static HWND gTestAgentWindow;
static const char* testAgentSide(const Object* critter);
#endif
static int gTestAgentPort;

void testAgentParseArguments(int argc, char** argv)
{
    // Windows only. Elsewhere the agent stays inactive, so input is never detached.
#ifdef _WIN32
    static constexpr char prefix[] = "--test-agent=";

    for (int arg = 1; arg < argc; arg++) {
        if (strncmp(argv[arg], prefix, sizeof(prefix) - 1) != 0) {
            continue;
        }

        gTestAgentPort = atoi(argv[arg] + sizeof(prefix) - 1);
        if (gTestAgentPort <= 0 || gTestAgentPort > 65535) {
            exit(EXIT_FAILURE);
        }

        // Test runs always show a background windowed instance (never hidden).
        gTestAgentHidesWindow = false;

        // Opening the game must not take the keyboard from the user.
        SDL_SetHint(SDL_HINT_WINDOW_NO_ACTIVATION_WHEN_SHOWN, "1");
        return;
    }
#endif
}

bool testAgentIsActive()
{
    return gTestAgentPort != 0;
}

bool testAgentControlsInput()
{
    return testAgentIsActive() && (!gTestAgentManual || gTestAgentClicking);
}

void testAgentSetMainMenu(bool active)
{
    gTestAgentMainMenu = active;
}

void testAgentSetInGame(bool active)
{
    gTestAgentInGame = active;
}

#ifdef _WIN32

static constexpr Uint32 kHeartbeatIntervalMs = 1000;

static SOCKET gTestAgentSocket = INVALID_SOCKET;
static Uint32 gTestAgentLastHeartbeat;
static const char* gTestAgentLastScreen;
static std::string gTestAgentLastDialog;
static int gTestAgentStateRevision = 0;
static bool gTestAgentTraceBranches = false;
static int gTestAgentDroppedEvents = 0;
static std::set<std::string> gTestAgentSeenBranches;
static std::map<std::string, std::string> gTestAgentLastSnapshot;

struct TestAgentMouse {
    int x;
    int y;
    bool leftButton;
    bool rightButton;
};

// One click or key at a time, finished when the player stands still again.
enum class TestAgentActionPhase {
    None,
    Move,
    Press,
    Release,
    Settle,
};

static TestAgentMouse gTestAgentMouse;
static TestAgentActionPhase gTestAgentActionPhase = TestAgentActionPhase::None;
static bool gTestAgentActionRightButton;
static Uint32 gTestAgentPhaseStart;
static Uint32 gTestAgentIdleSince;
static std::string gTestAgentScreenshotFile;
static int gTestAgentActionStartTile;
// A sped up clock would turn a click into a hold, so clicks run at normal speed.
static std::optional<ScopedGameSpeedPause> gTestAgentSpeedPause;

// Long enough for the cursor to follow, short of the hold that opens a menu.
static constexpr Uint32 kMoveMs = 300;
static constexpr Uint32 kPressMs = 80;
static constexpr Uint32 kIdleMs = 600;
static constexpr Uint32 kActionTimeoutMs = 30000;

static void testAgentAppendString(std::string& json, const char* text);

static const char* testAgentScreenName()
{
    // Most specific first: several flags can be set at once.
    static const struct {
        GameMode::Flags flag;
        const char* name;
    } screens[] = {
        { GameMode::kBarter, "barter" },
        { GameMode::kDialogReview, "dialog-review" },
        { GameMode::kLoot, "loot" },
        { GameMode::kUseOn, "use-on" },
        { GameMode::kSkilldex, "skilldex" },
        { GameMode::kInventory, "inventory" },
        { GameMode::kAutomap, "automap" },
        { GameMode::kPipboy, "pipboy" },
        { GameMode::kEditor, "character-editor" },
        { GameMode::kHelp, "help" },
        { GameMode::kPreferences, "preferences" },
        { GameMode::kSaveGame, "save-game" },
        { GameMode::kLoadGame, "load-game" },
        { GameMode::kOptions, "options" },
        { GameMode::kDialog, "dialog" },
        { GameMode::kWorldmap, "worldmap" },
        { GameMode::kPlayerTurn, "combat-player-turn" },
        { GameMode::kCombat, "combat" },
    };

    // The called shot window has no game mode of its own. Keys 0-7 pick a body part, 4 is the torso.
    if (combatIsSelectingHitLocation()) {
        return "combat-called-shot";
    }

    for (const auto& screen : screens) {
        if (GameMode::isInGameMode(screen.flag)) {
            return screen.name;
        }
    }

    if (gameMovieIsPlaying()) {
        return "movie";
    }

    if (gTestAgentMainMenu) {
        return "main-menu";
    }

    return gTestAgentInGame ? "field" : "unknown";
}

static void testAgentClose()
{
    if (gTestAgentSocket != INVALID_SOCKET) {
        closesocket(gTestAgentSocket);
        gTestAgentSocket = INVALID_SOCKET;
        WSACleanup();
    }
}

static void testAgentSend(const char* line)
{
    if (gTestAgentSocket == INVALID_SOCKET) {
        return;
    }

    // Lines are short and the peer is local, so a partial send means the
    // driver stopped reading. Treat it as gone.
    int length = static_cast<int>(strlen(line));
    if (send(gTestAgentSocket, line, length, 0) != length) {
        debugPrint("TEST AGENT: driver connection lost\n");
        testAgentClose();
    }
}

// Runs a compiled script to completion. Its top level code calls `start`.
static bool testAgentRunScript(const char* path)
{
    if (!gTestAgentInGame) {
        return false;
    }

    Program* program = programCreateByPath(path);
    if (program == nullptr) {
        return false;
    }

    scriptDetachedContextRegister(program, DetachedScriptOwnerKind::GlobalScript);
    programInterpret(program, -1);

    scriptDetachedContextUnregister(program);
    programFree(program);
    return true;
}

static void testAgentAppendString(std::string& json, const char* text)
{
    json += '"';
    const unsigned char* s = reinterpret_cast<const unsigned char*>(text != nullptr ? text : "");
    while (*s != '\0') {
        unsigned char byte = *s;
        if (byte == '"' || byte == '\\') {
            json += '\\';
            json += static_cast<char>(byte);
            s++;
        } else if (byte == '\n') {
            json += "\\n";
            s++;
        } else if (byte == '\r') {
            json += "\\r";
            s++;
        } else if (byte == '\t') {
            json += "\\t";
            s++;
        } else if (byte < 0x20) {
            char escaped[8];
            snprintf(escaped, sizeof(escaped), "\\u%04x", byte);
            json += escaped;
            s++;
        } else if (byte < 0x80) {
            json += static_cast<char>(byte);
            s++;
        } else if ((byte & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
            json += static_cast<char>(s[0]);
            json += static_cast<char>(s[1]);
            s += 2;
        } else if ((byte & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
            json += static_cast<char>(s[0]);
            json += static_cast<char>(s[1]);
            json += static_cast<char>(s[2]);
            s += 3;
        } else if ((byte & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
            json += static_cast<char>(s[0]);
            json += static_cast<char>(s[1]);
            json += static_cast<char>(s[2]);
            json += static_cast<char>(s[3]);
            s += 4;
        } else {
            // Single-byte legacy encoding (CP1252/Latin-1): preserve codepoint without dropping bytes.
            char escaped[8];
            snprintf(escaped, sizeof(escaped), "\\u%04x", byte);
            json += escaped;
            s++;
        }
    }
    json += '"';
}

bool testAgentHandleDebugMessage(const char* message)
{
    static constexpr char prefix[] = "@eval ";

    int id;
    int valueStart = 0;
    if (!testAgentIsActive()
        || strncmp(message, prefix, sizeof(prefix) - 1) != 0
        || sscanf(message + sizeof(prefix) - 1, "%d %n", &id, &valueStart) != 1) {
        return false;
    }

    std::string line = "{\"type\":\"eval\",\"id\":" + std::to_string(id) + ",\"value\":";
    testAgentAppendString(line, message + sizeof(prefix) - 1 + valueStart);
    line += "}\n";
    testAgentSend(line.c_str());
    return true;
}

void testAgentHandleMonitorMessage(const char* message)
{
    if (!testAgentIsActive()) {
        return;
    }

    std::string line = "{\"type\":\"monitor\",\"text\":";
    testAgentAppendString(line, message);
    line += "}\n";
    testAgentSend(line.c_str());
}

static constexpr int kObserveRadius = 30;

// The map viewport ends where the interface bar starts.
static bool testAgentOnMap(int x, int y)
{
    return x >= 0 && y >= 0 && x < screenGetWidth() && y < screenGetHeight() - INTERFACE_BAR_HEIGHT;
}

// A screen point where a click hits this object and not something in front.
static bool testAgentFindClickPoint(Object* object, int* x, int* y)
{
    Rect rect;
    objectGetRect(object, &rect);

    // Middle first, then towards the edges.
    static constexpr int kSteps[] = { 4, 3, 5, 2, 6, 1, 7 };
    for (int row : kSteps) {
        for (int column : kSteps) {
            int pointX = rect.left + (rect.right - rect.left) * column / 8;
            int pointY = rect.top + (rect.bottom - rect.top) * row / 8;
            if (testAgentOnMap(pointX, pointY)
                && gameMouseGetObjectAt(pointX, pointY, OBJ_TYPE_INVALID, true, gElevation) == object) {
                *x = pointX;
                *y = pointY;
                return true;
            }
        }
    }

    return false;
}

static void testAgentAppendPoint(std::string& line, int x, int y)
{
    line += ",\"at\":[" + std::to_string(x) + "," + std::to_string(y) + "]";
}

// Hexes to walk to stand next to the object, where a melee hit or a use starts.
// -1 when there is no way there.
static int testAgentStepsTo(Object* object, int distance)
{
    if (distance <= 1) {
        return 0;
    }

    int length = _make_path(gDude, gDude->tile, object->tile, nullptr, 0);
    return length != 0 ? length - 1 : -1;
}

static void testAgentAppendSteps(std::string& line, int steps)
{
    line += ",\"steps\":" + std::to_string(steps);
    if (steps > 0 && isInCombat()) {
        line += ",\"walkAp\":" + std::to_string(critterGetMovementPointCostAdjustedForCrippledLegs(gDude, steps));
    }
}

// Unreachable sorts last.
static int testAgentSortKey(int steps, int distance)
{
    return steps >= 0 ? steps : 100000 + distance;
}

static const char* testAgentObjectKind(Object* object)
{
    switch (FrmId(object).objectType()) {
    case OBJ_TYPE_CRITTER:
        return critterIsDead(object) ? "corpse" : "critter";
    case OBJ_TYPE_ITEM:
        return itemGetType(object) == ITEM_TYPE_CONTAINER ? "container" : "item";
    case OBJ_TYPE_SCENERY:
        if (objectIsDoor(object)) {
            return "door";
        }
        // Plain decoration is noise.
        return _obj_action_can_use(object) || object->sid != -1 ? "scenery" : nullptr;
    default:
        return nullptr;
    }
}

static void testAgentAppendHand(std::string& line)
{
    Object* item = nullptr;
    if (interfaceGetActiveItem(&item) != 0 || item == nullptr) {
        return;
    }

    line += ",\"hand\":";
    testAgentAppendString(line, objectGetName(item));
    if (itemGetType(item) == ITEM_TYPE_WEAPON && ammoGetCapacity(item) > 0) {
        line += ",\"ammo\":[" + std::to_string(ammoGetQuantity(item)) + "," + std::to_string(ammoGetCapacity(item)) + "]";
    }
}

// What is around the player, in text, so no picture is needed to decide.
static void testAgentObserveWorldMap(int partyX, int partyY, bool walking)
{
    std::string line = "{\"type\":\"observe\",\"screen\":\"worldmap\",\"player\":{\"tile\":" + std::to_string(gDude->tile)
        + ",\"hp\":[" + std::to_string(critterGetHitPoints(gDude)) + "," + std::to_string(critterGetStat(gDude, STAT_MAXIMUM_HIT_POINTS)) + "]},\"party\":{\"walking\":" + (walking ? "true" : "false");
    if (partyX != -1) {
        testAgentAppendPoint(line, partyX, partyY);
    }
    line += "},\"objects\":[],\"areas\":[";

    char name[64];
    int x;
    int y;
    bool known;
    bool visited;
    bool first = true;
    for (int index = 0; wmGetAreaView(index, name, sizeof(name), &x, &y, &known, &visited); index++) {
        if (!known) {
            continue;
        }

        line += first ? "{\"name\":" : ",{\"name\":";
        first = false;
        testAgentAppendString(line, name);
        line += std::string(",\"visited\":") + (visited ? "true" : "false");
        if (x != -1) {
            testAgentAppendPoint(line, x, y);
        }
        line += "}";
    }
    line += "]}\n";
    testAgentSend(line.c_str());
}

static void testAgentObserve(int radius)
{
    if (!gTestAgentInGame) {
        testAgentSend("{\"type\":\"error\",\"message\":\"not in game\"}\n");
        return;
    }

    int partyX;
    int partyY;
    bool walking;
    if (worldmapGetWindow() != -1 && wmGetPartyView(&partyX, &partyY, &walking)) {
        testAgentObserveWorldMap(partyX, partyY, walking);
        return;
    }

    std::string line = "{\"type\":\"observe\",\"map\":";
    testAgentAppendString(line, mapGetName(mapGetCurrentMap(), gDude->elevation));
    line += ",\"screen\":\"";
    line += testAgentScreenName();
    line += "\",\"player\":{\"tile\":" + std::to_string(gDude->tile)
        + ",\"elevation\":" + std::to_string(static_cast<int>(gDude->elevation))
        + ",\"hp\":[" + std::to_string(critterGetHitPoints(gDude)) + "," + std::to_string(critterGetStat(gDude, STAT_MAXIMUM_HIT_POINTS)) + "]"
        + ",\"combatants\":" + std::to_string(combatGetCombatantCount())
        + ",\"ap\":[" + std::to_string(gDude->data.critter.combat.ap) + "," + std::to_string(critterGetStat(gDude, STAT_MAXIMUM_ACTION_POINTS)) + "]"
        + ",\"cursor\":" + std::to_string(static_cast<int>(gameMouseGetMode()));
    testAgentAppendHand(line);
    line += "},\"objects\":[";

    // Written nearest first, by walking distance.
    std::multimap<int, std::string> entries;
    // One exit per destination, the nearest reachable grid stands for it.
    std::map<int, std::pair<int, Object*>> exits;

    // Collected first: the engine has one shared search position, and the hit
    // test and path search below would disturb it.
    std::vector<Object*> objects;
    for (Object* object = objectFindFirstAtElevation(gDude->elevation); object != nullptr; object = objectFindNextAtElevation()) {
        objects.push_back(object);
    }

    for (Object* object : objects) {
        if (object == gDude || (object->flags & OBJECT_HIDDEN) != 0) {
            continue;
        }

        int distance = objectGetDistanceBetween(gDude, object);
        if (FrmId(object).objectType() == OBJ_TYPE_MISC) {
            if (isExitGridAt(object->tile, gDude->elevation)) {
                auto found = exits.find(object->data.misc.map);
                if ((found == exits.end() || distance < found->second.first) && testAgentStepsTo(object, distance) >= 0) {
                    exits[object->data.misc.map] = { distance, object };
                }
            }
            continue;
        }

        const char* kind = testAgentObjectKind(object);
        if (kind == nullptr) {
            continue;
        }

        // Everything clickable on screen, and what is close but out of view.
        int x;
        int y;
        bool clickable = testAgentFindClickPoint(object, &x, &y);
        if (!clickable && distance > radius) {
            continue;
        }

        int steps = testAgentStepsTo(object, distance);
        std::string entry = std::string("{\"kind\":\"") + kind + "\",\"name\":";
        testAgentAppendString(entry, objectGetName(object));
        entry += ",\"tile\":" + std::to_string(object->tile) + ",\"dist\":" + std::to_string(distance);
        testAgentAppendSteps(entry, steps);
        if (strcmp(kind, "door") == 0) {
            entry += std::string(",\"open\":") + (objectIsOpen(object) != 0 ? "true" : "false");
        }
        if (strcmp(kind, "critter") == 0) {
            if (_obj_action_can_talk_to(object)) {
                entry += ",\"talk\":true";
            }
            // Hostile: its current target is on the player's side. An ally hit
            // by an ally stays an ally.
            const char* side = testAgentSide(object);
            entry += std::string(",\"side\":\"") + side + "\"";
            if (isInCombat() && strcmp(side, "hostile") == 0) {
                entry += ",\"hostile\":true";
            }
        }

        if (clickable) {
            testAgentAppendPoint(entry, x, y);
        }
        entry += "}";
        entries.emplace(testAgentSortKey(steps, distance), entry);
    }

    for (const auto& exit : exits) {
        Object* grid = exit.second.second;
        std::string entry = "{\"kind\":\"exit\",\"to\":";
        // No map number means the grid leads out to the world map.
        testAgentAppendString(entry, exit.first > 0 ? mapGetName(static_cast<Map>(exit.first), static_cast<MapElevation>(grid->data.misc.elevation)) : "world map");
        entry += ",\"tile\":" + std::to_string(grid->tile) + ",\"dist\":" + std::to_string(exit.second.first);
        // The grid hex itself must be stepped on.
        int steps = _make_path(gDude, gDude->tile, grid->tile, nullptr, 0);
        testAgentAppendSteps(entry, steps);

        int x;
        int y;
        if (tileToScreenXY(grid->tile, &x, &y) == 0 && testAgentOnMap(x + 16, y + 8)) {
            testAgentAppendPoint(entry, x + 16, y + 8);
        }
        entry += "}";
        entries.emplace(testAgentSortKey(steps, exit.second.first), entry);
    }

    const char* separator = "";
    for (const auto& entry : entries) {
        line += separator;
        line += entry.second;
        separator = ",";
    }
    line += "]}\n";
    testAgentSend(line.c_str());
}

// Queues a map change the main loop carries out, like a script's load_map.
// Without a tile the map's own entry point is used.
static bool testAgentTeleport(const char* mapName, int tile, int elevation)
{
    if (strcmp(testAgentScreenName(), "field") != 0) {
        return false;
    }

    // The lookup cuts the extension off its argument.
    char name[64];
    snprintf(name, sizeof(name), "%s", mapName);
    MapTransition transition = {};
    transition.map = wmMapMatchNameToIdx(name);
    // An unknown name would open the world map instead.
    if (static_cast<int>(transition.map) < 0) {
        return false;
    }

    transition.tile = tile;
    transition.elevation = static_cast<MapElevation>(elevation);
    return mapSetTransition(&transition) == 0;
}

// Screen point of a hex, or of the nearest free hex next to it.
static void testAgentSendPoint(int tile, bool beside)
{
    if (!gTestAgentInGame) {
        testAgentSend("{\"type\":\"point\",\"tile\":-1}\n");
        return;
    }

    if (beside) {
        int best = -1;
        int bestSteps = 0;
        for (int direction = 0; direction < 6; direction++) {
            int neighbor = tileGetTileInDirection(tile, static_cast<Rotation>(direction), 1);
            int steps = _make_path(gDude, gDude->tile, neighbor, nullptr, 1);
            if (neighbor == gDude->tile) {
                steps = 0;
            } else if (steps == 0) {
                continue;
            }

            if (best == -1 || steps < bestSteps) {
                best = neighbor;
                bestSteps = steps;
            }
        }
        tile = best;
    }

    int x;
    int y;
    std::string line = "{\"type\":\"point\",\"tile\":" + std::to_string(tile);
    if (tile != -1 && tileToScreenXY(tile, &x, &y) == 0 && testAgentOnMap(x + 16, y + 8)) {
        testAgentAppendPoint(line, x + 16, y + 8);
    }
    line += "}\n";
    testAgentSend(line.c_str());
}

// Game clock, plus the separate settings that pace movement and screen changes.
static void testAgentSetSpeed(int percent)
{
    percent = std::clamp(percent, 100, 1000);
    settings.speed.enabled = true;
    settings.speed.initial_percent = percent;
    bool fast = percent > 100;
    settings.preferences.running = fast;
    settings.preferences.player_speedup = fast;
    settings.preferences.combat_speed = fast ? 50 : 0;
    settings.ui.anim_speed = fast ? 100.0 : 1.0;
    gameSpeedReset();
}

static Object* testAgentExitGridAt(int tile)
{
    if (!isExitGridAt(tile, gDude->elevation)) {
        return nullptr;
    }

    for (Object* object = objectFindFirstAtElevation(gDude->elevation); object != nullptr; object = objectFindNextAtElevation()) {
        if (object->tile == tile && FrmId(object).objectType() == OBJ_TYPE_MISC) {
            return object;
        }
    }

    return nullptr;
}

// The farthest hex on the way to a tile that is still on screen.
static void testAgentSendToward(int tile)
{
    int shown = -1;
    int shownX = 0;
    int shownY = 0;
    unsigned char rotations[kPathfinderMaxPathLength];
    int length = gTestAgentInGame ? _make_path(gDude, gDude->tile, tile, rotations, 0) : 0;
    int step = gTestAgentInGame ? gDude->tile : -1;
    for (int index = 0; index < length; index++) {
        step = tileGetTileInDirection(step, static_cast<Rotation>(rotations[index]), 1);
        int x;
        int y;
        // A margin keeps the click off the screen edges, which scroll.
        if (step != tile && tileToScreenXY(step, &x, &y) == 0 && testAgentOnMap(x - 30, y - 30) && testAgentOnMap(x + 62, y + 46)) {
            shown = step;
            shownX = x + 16;
            shownY = y + 8;
        }
    }

    // Any hex of an exit grid does: take the nearest one with the same
    // destination that is on screen.
    Object* grid = gTestAgentInGame ? testAgentExitGridAt(tile) : nullptr;
    if (grid != nullptr) {
        int bestSteps = 0;
        std::vector<Object*> grids;
        for (Object* object = objectFindFirstAtElevation(gDude->elevation); object != nullptr; object = objectFindNextAtElevation()) {
            if (FrmId(object).objectType() == OBJ_TYPE_MISC && isExitGridAt(object->tile, gDude->elevation) && object->data.misc.map == grid->data.misc.map) {
                grids.push_back(object);
            }
        }

        for (Object* other : grids) {
            int x;
            int y;
            if (tileToScreenXY(other->tile, &x, &y) != 0 || !testAgentOnMap(x + 16, y + 8)) {
                continue;
            }

            int steps = _make_path(gDude, gDude->tile, other->tile, nullptr, 0);
            if (steps > 0 && (bestSteps == 0 || steps < bestSteps)) {
                bestSteps = steps;
                shown = other->tile;
                shownX = x + 16;
                shownY = y + 8;
            }
        }
    }

    std::string line = "{\"type\":\"point\",\"tile\":" + std::to_string(shown);
    if (shown != -1) {
        testAgentAppendPoint(line, shownX, shownY);
    }
    line += "}\n";
    testAgentSend(line.c_str());
}

static void testAgentStartPhase(TestAgentActionPhase phase)
{
    gTestAgentActionPhase = phase;
    gTestAgentClicking = true;
    gTestAgentPhaseStart = SDL_GetTicks();
    gTestAgentIdleSince = 0;
}

static void testAgentAdvanceAction()
{
    Uint32 now = SDL_GetTicks();
    Uint32 elapsed = now - gTestAgentPhaseStart;

    switch (gTestAgentActionPhase) {
    case TestAgentActionPhase::None:
        return;
    case TestAgentActionPhase::Move:
        if (elapsed >= kMoveMs) {
            (gTestAgentActionRightButton ? gTestAgentMouse.rightButton : gTestAgentMouse.leftButton) = true;
            testAgentStartPhase(TestAgentActionPhase::Press);
        }
        return;
    case TestAgentActionPhase::Press:
        if (elapsed >= kPressMs) {
            gTestAgentMouse.leftButton = false;
            gTestAgentMouse.rightButton = false;
            testAgentStartPhase(TestAgentActionPhase::Release);
        }
        return;
    case TestAgentActionPhase::Release:
        // Let the game read the released button before judging idleness.
        if (elapsed >= kPressMs) {
            gTestAgentSpeedPause.reset();
            testAgentStartPhase(TestAgentActionPhase::Settle);
        }
        return;
    case TestAgentActionPhase::Settle:
        break;
    }

    bool busy = gTestAgentInGame && animationIsBusy(gDude) != 0;
    if (busy) {
        gTestAgentIdleSince = 0;
    } else if (gTestAgentIdleSince == 0) {
        gTestAgentIdleSince = now;
    }

    // What follows an action also happens faster.
    Uint32 quietMs = std::max(kIdleMs * 100 / static_cast<Uint32>(gameSpeedGetPercent()), 200u);
    bool idle = gTestAgentIdleSince != 0 && now - gTestAgentIdleSince >= quietMs;
    if (!idle && elapsed < kActionTimeoutMs) {
        return;
    }

    std::string line = "{\"type\":\"action-done\",\"reason\":\"";
    line += idle ? "idle" : "timeout";
    line += "\",\"screen\":\"";
    line += testAgentScreenName();
    line += "\"";
    if (gTestAgentInGame) {
        line += ",\"from\":" + std::to_string(gTestAgentActionStartTile)
            + ",\"tile\":" + std::to_string(gDude->tile)
            + ",\"cursor\":" + std::to_string(static_cast<int>(gameMouseGetMode()));
    }
    line += "}\n";
    gTestAgentActionPhase = TestAgentActionPhase::None;
    gTestAgentClicking = false;
    testAgentSend(line.c_str());
}

static int testAgentWritePng(int width, int height, unsigned char* data, unsigned char* palette)
{
    std::vector<unsigned char> image(static_cast<size_t>(width) * height * 3);
    for (size_t index = 0; index < static_cast<size_t>(width) * height; index++) {
        image[index * 3] = palette[data[index] * 3] << 2;
        image[index * 3 + 1] = palette[data[index] * 3 + 1] << 2;
        image[index * 3 + 2] = palette[data[index] * 3 + 2] << 2;
    }

    return lodepng::encode(gTestAgentScreenshotFile, image, width, height, LCT_RGB, 8) == 0 ? 0 : -1;
}

static void testAgentSendText(const char* type, const char* text)
{
    std::string line = std::string("{\"type\":\"") + type + "\",\"text\":";
    testAgentAppendString(line, text);
    line += "}\n";
    testAgentSend(line.c_str());
}

void testAgentGetMouse(int* x, int* y, bool* leftButton, bool* rightButton)
{
    *x = gTestAgentMouse.x;
    *y = gTestAgentMouse.y;
    *leftButton = gTestAgentMouse.leftButton;
    *rightButton = gTestAgentMouse.rightButton;
}

void testAgentHandleDebugLog(const char* message)
{
    // Sending can itself log, when the driver is gone.
    static bool sending;
    if (!testAgentIsActive() || sending) {
        return;
    }

    sending = true;
    testAgentSendText("log", message);
    sending = false;
}

void testAgentHandleFloatingText(const Object* speaker, const char* text)
{
    if (!testAgentIsActive()) {
        return;
    }

    std::string line = "{\"type\":\"float\"";
    if (speaker != nullptr) {
        line += ",\"tile\":" + std::to_string(speaker->tile) + ",\"name\":";
        testAgentAppendString(line, objectGetName(const_cast<Object*>(speaker)));
    }
    line += ",\"text\":";
    testAgentAppendString(line, text);
    line += "}\n";
    testAgentSend(line.c_str());
}

void testAgentHandlePopup(const char* title, const char** body, int bodyLength)
{
    if (!testAgentIsActive()) {
        return;
    }

    std::string text = title != nullptr ? title : "";
    for (int index = 0; index < bodyLength; index++) {
        text += "\n";
        text += body[index];
    }
    testAgentSendText("popup", text.c_str());
}

void testAgentHandleScriptProc(const Object* owner, int proc, int scriptIndex)
{
    // Background and per-frame procedures would drown the rest.
    switch (proc) {
    case SCRIPT_PROC_SPATIAL:
    case SCRIPT_PROC_PICKUP:
    case SCRIPT_PROC_DROP:
    case SCRIPT_PROC_USE:
    case SCRIPT_PROC_USE_OBJ_ON:
    case SCRIPT_PROC_USE_SKILL_ON:
    case SCRIPT_PROC_TALK:
    case SCRIPT_PROC_DAMAGE:
    case SCRIPT_PROC_DESTROY:
    case SCRIPT_PROC_PUSH:
        break;
    default:
        return;
    }

    if (!testAgentIsActive()) {
        return;
    }

    char script[16] = "";
    scriptsGetFileName(scriptIndex, script, sizeof(script));

    std::string line = std::string("{\"type\":\"event\",\"name\":\"script\",\"proc\":\"") + gScriptProcNames[proc] + "\",\"script\":";
    testAgentAppendString(line, script);
    line += ",\"sid\":" + std::to_string(scriptIndex + 1);
    if (owner != nullptr) {
        line += ",\"instance\":" + std::to_string(owner->id) + ",\"tile\":" + std::to_string(owner->tile) + ",\"target\":";
        testAgentAppendString(line, objectGetName(const_cast<Object*>(owner)));
    }
    line += "}\n";
    testAgentSend(line.c_str());
}

bool testAgentHidesWindow()
{
    return gTestAgentHidesWindow;
}

void testAgentShowWindow(SDL_Window* window)
{
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (gTestAgentHidesWindow || !SDL_GetWindowWMInfo(window, &info)) {
        return;
    }

    gTestAgentWindow = info.info.win.window;
    SetWindowLongPtrA(gTestAgentWindow, GWL_EXSTYLE, GetWindowLongPtrA(gTestAgentWindow, GWL_EXSTYLE) | WS_EX_NOACTIVATE | WS_EX_APPWINDOW);
    ShowWindow(gTestAgentWindow, SW_SHOWNOACTIVATE);
    SetWindowPos(gTestAgentWindow, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static const char* testAgentSide(const Object* critter)
{
    int team = gDude->data.critter.combat.team;
    if (critter->data.critter.combat.team == team) {
        return "ally";
    }

    const Object* target = critter->data.critter.combat.whoHitMe;
    return target != nullptr && target->data.critter.combat.team == team ? "hostile" : "neutral";
}

static void testAgentAppendCritter(std::string& line, const Object* critter)
{
    Object* object = const_cast<Object*>(critter);
    line += "{\"name\":";
    testAgentAppendString(line, objectGetName(object));
    if (FrmId(object).objectType() == OBJ_TYPE_CRITTER) {
        Dam results = critter->data.critter.combat.results;
        line += ",\"side\":\"" + std::string(critter == gDude ? "you" : testAgentSide(critter)) + "\""
            + ",\"team\":" + std::to_string(critter->data.critter.combat.team)
            + ",\"hp\":" + std::to_string(critterGetHitPoints(object));
        if ((results & DAM_DEAD) != DAM_NONE) {
            line += ",\"dead\":true";
        }
        if ((results & DAM_KNOCKED_OUT) != DAM_NONE) {
            line += ",\"knockedOut\":true";
        }
        if ((critter->data.critter.combat.maneuver & (CRITTER_MANEUVER_DISENGAGING | CRITTER_MANUEVER_FLEEING)) != CRITTER_MANEUVER_NONE) {
            line += ",\"fled\":true";
        }
    }
    line += ",\"tile\":" + std::to_string(critter->tile) + "}";
}

void testAgentHandleAttack(const Attack* attack)
{
    if (!testAgentIsActive() || attack->attacker == nullptr || attack->defender == nullptr) {
        return;
    }

    std::string line = "{\"type\":\"event\",\"name\":\"attack\",\"by\":";
    testAgentAppendCritter(line, attack->attacker);
    line += ",\"at\":";
    testAgentAppendCritter(line, attack->defender);
    line += std::string(",\"hit\":") + ((attack->attackerFlags & DAM_HIT) != DAM_NONE ? "true" : "false")
        + ",\"damage\":" + std::to_string((attack->attackerFlags & DAM_HIT) != DAM_NONE ? attack->defenderDamage : 0) + "}\n";
    testAgentSend(line.c_str());
}

void testAgentHandleFlee(const Object* critter)
{
    if (!testAgentIsActive()) {
        return;
    }

    std::string line = "{\"type\":\"event\",\"name\":\"flee\",\"who\":";
    testAgentAppendCritter(line, critter);
    line += "}\n";
    testAgentSend(line.c_str());
}

void testAgentHandleCombat(bool starting, Object* const* combatants, int count)
{
    if (!testAgentIsActive()) {
        return;
    }

    std::string line = std::string("{\"type\":\"event\",\"name\":\"") + (starting ? "combat-start" : "combat-end") + "\",\"combatants\":[";
    for (int index = 0; index < count; index++) {
        line += index == 0 ? "" : ",";
        testAgentAppendCritter(line, combatants[index]);
    }
    line += "]}\n";
    testAgentSend(line.c_str());
}

void testAgentHandleDoor(const Object* door, bool open)
{
    if (!testAgentIsActive()) {
        return;
    }

    gTestAgentStateRevision++;
    std::string line = std::string("{\"type\":\"event\",\"name\":\"") + (open ? "door-opened" : "door-closed")
        + "\",\"tile\":" + std::to_string(door->tile) + "}\n";
    testAgentSend(line.c_str());
}

void testAgentHandleGlobalVar(int variable, int from, int to)
{
    // Loading and starting a game write them all.
    if (!testAgentIsActive() || !gTestAgentInGame) {
        return;
    }

    gTestAgentStateRevision++;
    std::string line = "{\"type\":\"event\",\"name\":\"variable\",\"id\":" + std::to_string(variable)
        + ",\"from\":" + std::to_string(from) + ",\"to\":" + std::to_string(to) + "}\n";
    testAgentSend(line.c_str());
}

struct TestAgentScriptError {
    std::string script;
    std::string procedure;
    std::string parent;
    std::string message;
    int offset;
    int procedureOffset;
    int opcode;
    int count;
    Uint32 firstTime;
    Uint32 lastTime;
};

static std::map<std::string, TestAgentScriptError> gTestAgentScriptErrors;

static void testAgentSendScriptError(const char* name, const TestAgentScriptError& error)
{
    std::string line = std::string("{\"type\":\"event\",\"name\":\"") + name + "\",\"script\":";
    testAgentAppendString(line, error.script.c_str());
    line += ",\"proc\":";
    testAgentAppendString(line, error.procedure.c_str());
    line += ",\"offset\":" + std::to_string(error.offset) + ",\"procOffset\":" + std::to_string(error.procedureOffset);
    line += ",\"opcode\":" + std::to_string(error.opcode) + ",\"parent\":";
    testAgentAppendString(line, error.parent.c_str());
    line += ",\"message\":";
    testAgentAppendString(line, error.message.c_str());
    line += ",\"count\":" + std::to_string(error.count) + ",\"first\":" + std::to_string(error.firstTime) + ",\"last\":" + std::to_string(error.lastTime) + "}\n";
    testAgentSend(line.c_str());
}

void testAgentHandleBranch(const Program* program, int offset, bool taken)
{
    if (!gTestAgentTraceBranches || !testAgentIsActive() || program == nullptr || program->name == nullptr) {
        return;
    }

    std::string key = std::string(program->name) + "|" + std::to_string(offset) + "|" + (taken ? "1" : "0");
    if (!gTestAgentSeenBranches.insert(key).second) {
        return;
    }

    std::string line = "{\"type\":\"event\",\"name\":\"branch\",\"script\":";
    testAgentAppendString(line, program->name);
    line += ",\"offset\":" + std::to_string(offset) + ",\"taken\":" + (taken ? "true" : "false") + "}\n";
    testAgentSend(line.c_str());
}

void testAgentHandleScriptError(const char* message)
{
    if (!testAgentIsActive()) {
        return;
    }

    ProgramCallSite site;
    if (!programGetCallSite(&site)) {
        return;
    }

    std::string text = message != nullptr ? message : "";
    while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) {
        text.pop_back();
    }
    while (!text.empty() && text.front() == '\n') {
        text.erase(text.begin());
    }

    const std::string key = std::string(site.script) + "|" + std::to_string(site.offset) + "|" + text;
    const Uint32 now = SDL_GetTicks();
    auto found = gTestAgentScriptErrors.find(key);
    if (found == gTestAgentScriptErrors.end()) {
        TestAgentScriptError error;
        error.script = site.script;
        error.procedure = site.procedure;
        error.parent = site.parentScript != nullptr ? site.parentScript : "";
        error.message = text;
        error.offset = site.offset;
        error.procedureOffset = site.procedureOffset;
        error.opcode = site.opcode;
        error.count = 0;
        error.firstTime = now;
        error.lastTime = now;
        found = gTestAgentScriptErrors.emplace(key, error).first;
    }

    TestAgentScriptError& error = found->second;
    error.count++;
    error.lastTime = now;

    // Sent for the first, second, fourth, eighth... occurrence.
    if ((error.count & (error.count - 1)) == 0) {
        testAgentSendScriptError("script_error", error);
    }
}

static void testAgentSendScriptErrorSummary()
{
    for (const auto& entry : gTestAgentScriptErrors) {
        if (entry.second.count > 1) {
            testAgentSendScriptError("script_error_summary", entry.second);
        }
    }
}

void testAgentHandleHook(int hookType, int scriptCount, const char* argsJson, const char* returnsJson)
{
    if (!testAgentIsActive() || !gTestAgentInGame) {
        return;
    }

    std::string line = "{\"type\":\"event\",\"name\":\"hook\",\"hook\":" + std::to_string(hookType)
        + ",\"scripts\":" + std::to_string(scriptCount)
        + ",\"args\":" + argsJson + ",\"returns\":" + returnsJson + "}\n";
    testAgentSend(line.c_str());
}

static LONG WINAPI testAgentCrashFilter(EXCEPTION_POINTERS* exception)
{
    HANDLE file = CreateFileA("test-agent-crash.dmp", GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION information = { GetCurrentThreadId(), exception, FALSE };
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpNormal, &information, nullptr, nullptr);
        CloseHandle(file);
    }

    char line[128];
    snprintf(line, sizeof(line), "{\"type\":\"crash\",\"code\":%lu,\"dump\":\"test-agent-crash.dmp\"}\n",
        static_cast<unsigned long>(exception->ExceptionRecord->ExceptionCode));
    testAgentSend(line);
    return EXCEPTION_EXECUTE_HANDLER;
}

// Sends the reply and options once each time they change.
static void testAgentReportDialog()
{
    if (!gameDialogIsAwaitingChoice()) {
        gTestAgentLastDialog.clear();
        return;
    }

    std::string line = "{\"type\":\"dialog\",\"reply\":";
    testAgentAppendString(line, gameDialogGetReplyText());
    line += ",\"options\":[";
    for (int index = 0; index < gameDialogGetOptionCount(); index++) {
        if (index != 0) {
            line += ",";
        }
        testAgentAppendString(line, gameDialogGetOptionText(index));
    }
    line += "]}\n";

    if (line != gTestAgentLastDialog) {
        gTestAgentLastDialog = line;
        testAgentSend(line.c_str());
    }
}

// One command per line: {"cmd":"key","code":110}
// `code` is an engine key code (kb.h), so letters are their ASCII value.
// {"cmd":"eval","file":"agent_eval.int"} runs a compiled script.
// {"cmd":"observe","radius":30} describes the player and what is nearby.
// {"cmd":"center","tile":T} scrolls the view.
// {"cmd":"point","tile":T,"beside":0} gives the screen point of a hex, or of a free neighbor.
// {"cmd":"teleport","map":"x.map","tile":-1,"elevation":0} changes map, for test setup.
// {"cmd":"mouse","x":X,"y":Y,"left":0,"right":0} sets the raw state, for drag and hold.
// {"cmd":"click","x":X,"y":Y,"button":"left"} moves, clicks and ends with "action-done".
// {"cmd":"screenshot","file":"shot.png"}
// {"cmd":"slot","slot":N} picks the save slot F6 and F7 use.
// {"cmd":"toward","tile":T} gives an on screen hex on the way there.
// {"cmd":"speed","percent":1000} runs the game clock faster, 100 is normal.
// {"cmd":"crash"} faults on purpose, to check crash recording.
// Dialog options are chosen with the number keys.
static bool testAgentExtractJsonString(const char* json, const char* key, std::string& out)
{
    std::string needle = std::string("\"") + key + "\"";
    const char* pos = strstr(json, needle.c_str());
    if (pos == nullptr) {
        return false;
    }
    pos += needle.size();
    while (*pos == ' ' || *pos == '\t' || *pos == ':') {
        pos++;
    }
    if (*pos != '"') {
        return false;
    }
    pos++;
    out.clear();
    while (*pos != '\0' && *pos != '"') {
        if (*pos == '\\' && pos[1] != '\0') {
            pos++;
        }
        out += *pos++;
    }
    return *pos == '"';
}

static bool testAgentExtractJsonInt(const char* json, const char* key, int& out)
{
    std::string needle = std::string("\"") + key + "\"";
    const char* pos = strstr(json, needle.c_str());
    if (pos == nullptr) {
        return false;
    }
    pos += needle.size();
    while (*pos == ' ' || *pos == '\t' || *pos == ':') {
        pos++;
    }
    char* end = nullptr;
    long val = strtol(pos, &end, 10);
    if (end == pos) {
        return false;
    }
    out = static_cast<int>(val);
    return true;
}

static bool testAgentExtractJsonBool(const char* json, const char* key, bool& out)
{
    std::string needle = std::string("\"") + key + "\"";
    const char* pos = strstr(json, needle.c_str());
    if (pos == nullptr) {
        return false;
    }
    pos += needle.size();
    while (*pos == ' ' || *pos == '\t' || *pos == ':') {
        pos++;
    }
    if (strncmp(pos, "true", 4) == 0 || *pos == '1') {
        out = true;
        return true;
    }
    if (strncmp(pos, "false", 5) == 0 || *pos == '0') {
        out = false;
        return true;
    }
    return false;
}

static bool testAgentExtractJsonStringArray(const char* json, const char* key, std::vector<std::string>& out)
{
    std::string needle = std::string("\"") + key + "\"";
    const char* pos = strstr(json, needle.c_str());
    if (pos == nullptr) {
        return false;
    }
    pos += needle.size();
    while (*pos == ' ' || *pos == '\t' || *pos == ':') {
        pos++;
    }
    if (*pos != '[') {
        return false;
    }
    pos++;
    out.clear();
    while (*pos != '\0' && *pos != ']') {
        while (*pos == ' ' || *pos == '\t' || *pos == ',') {
            pos++;
        }
        if (*pos != '"') {
            break;
        }
        pos++;
        std::string item;
        while (*pos != '\0' && *pos != '"') {
            if (*pos == '\\' && pos[1] != '\0') {
                pos++;
            }
            item += *pos++;
        }
        if (*pos == '"') {
            pos++;
            out.push_back(item);
        }
    }
    return true;
}

static int testAgentLookupStatId(const std::string& name)
{
    if (name == "strength") return STAT_STRENGTH;
    if (name == "perception") return STAT_PERCEPTION;
    if (name == "endurance") return STAT_ENDURANCE;
    if (name == "charisma") return STAT_CHARISMA;
    if (name == "intelligence") return STAT_INTELLIGENCE;
    if (name == "agility") return STAT_AGILITY;
    if (name == "luck") return STAT_LUCK;
    if (name == "max_hp") return STAT_MAXIMUM_HIT_POINTS;
    if (name == "hp") return STAT_CURRENT_HIT_POINTS;
    char* end = nullptr;
    long n = strtol(name.c_str(), &end, 10);
    return (end != name.c_str() && *end == '\0' && n >= 0 && n < STAT_COUNT) ? static_cast<int>(n) : -1;
}

static int testAgentLookupSkillId(const std::string& name)
{
    if (name == "small_guns") return SKILL_SMALL_GUNS;
    if (name == "big_guns") return SKILL_BIG_GUNS;
    if (name == "energy_weapons") return SKILL_ENERGY_WEAPONS;
    if (name == "unarmed") return SKILL_UNARMED;
    if (name == "melee_weapons") return SKILL_MELEE_WEAPONS;
    if (name == "throwing") return SKILL_THROWING;
    if (name == "first_aid") return SKILL_FIRST_AID;
    if (name == "doctor") return SKILL_DOCTOR;
    if (name == "sneak") return SKILL_SNEAK;
    if (name == "lockpick") return SKILL_LOCKPICK;
    if (name == "steal") return SKILL_STEAL;
    if (name == "traps") return SKILL_TRAPS;
    if (name == "science") return SKILL_SCIENCE;
    if (name == "repair") return SKILL_REPAIR;
    if (name == "speech") return SKILL_SPEECH;
    if (name == "barter") return SKILL_BARTER;
    if (name == "gambling") return SKILL_GAMBLING;
    if (name == "outdoorsman") return SKILL_OUTDOORSMAN;
    char* end = nullptr;
    long n = strtol(name.c_str(), &end, 10);
    return (end != name.c_str() && *end == '\0' && n >= 0 && n < SKILL_COUNT) ? static_cast<int>(n) : -1;
}

static int testAgentLookupPerkId(const std::string& name)
{
    if (name == "smooth_talker") return PERK_SMOOTH_TALKER;
    char* end = nullptr;
    long n = strtol(name.c_str(), &end, 10);
    return (end != name.c_str() && *end == '\0' && n >= 0) ? static_cast<int>(n) : -1;
}

// Resolves one scoped fact key into a JSON object {"status":...,"value":...} and raw comparable value string.
static std::string testAgentReadFactJson(const std::string& key, std::string* rawValOut = nullptr)
{
    auto okInt = [&](int v) -> std::string {
        if (rawValOut) *rawValOut = std::to_string(v);
        return "{\"status\":\"ok\",\"value\":" + std::to_string(v) + "}";
    };
    auto okStr = [&](const char* s) -> std::string {
        std::string quoted;
        testAgentAppendString(quoted, s != nullptr ? s : "");
        if (rawValOut) *rawValOut = quoted;
        return "{\"status\":\"ok\",\"value\":" + quoted + "}";
    };
    auto fail = [&](const char* status, const char* detail) -> std::string {
        std::string res = std::string("{\"status\":\"") + status + "\",\"detail\":";
        testAgentAppendString(res, detail);
        res += "}";
        return res;
    };

    if (!gTestAgentInGame || gDude == nullptr) {
        return fail("inaccessible", "not in game");
    }

    if (key.rfind("global:", 0) == 0) {
        int id = atoi(key.c_str() + 7);
        return okInt(gameGetGlobalVar(static_cast<GameGlobalVar>(id)));
    }
    if (key.rfind("map:", 0) == 0) {
        size_t lastColon = key.rfind(':');
        int id = atoi(key.c_str() + lastColon + 1);
        if (lastColon > 3) {
            std::string reqMap = key.substr(4, lastColon - 4);
            const char* curMap = mapGetName(mapGetCurrentMap(), gDude->elevation);
            if (curMap != nullptr && reqMap != "*" && _stricmp(reqMap.c_str(), curMap) != 0) {
                return fail("stale", "requested map is not the active map");
            }
        }
        ProgramValue pv;
        pv.opcode = VALUE_TYPE_INT;
        pv.integerValue = 0;
        if (mapGetGlobalVar(id, pv) != 0) {
            return fail("absent", "map var out of range");
        }
        return okInt(pv.integerValue);
    }
    if (key.rfind("stat:dude:", 0) == 0) {
        int id = testAgentLookupStatId(key.substr(10));
        if (id < 0) return fail("unsupported", "unknown stat");
        return okInt(critterGetStat(gDude, static_cast<Stat>(id)));
    }
    if (key.rfind("skill:dude:", 0) == 0) {
        int id = testAgentLookupSkillId(key.substr(11));
        if (id < 0) return fail("unsupported", "unknown skill");
        return okInt(skillGetValue(gDude, static_cast<Skill>(id)));
    }
    if (key.rfind("perk:dude:", 0) == 0) {
        int id = testAgentLookupPerkId(key.substr(10));
        if (id < 0) return fail("unsupported", "unknown perk");
        return okInt(perkGetRank(gDude, static_cast<Perk>(id)));
    }
    if (key == "caps:dude") {
        return okInt(itemGetTotalCaps(gDude));
    }
    if (key.rfind("item:dude:", 0) == 0) {
        int pid = atoi(key.c_str() + 10);
        int total = 0;
        for (int i = 0; i < gDude->data.inventory.length; i++) {
            const InventoryItem& entry = gDude->data.inventory.items[i];
            if (entry.item != nullptr && entry.item->pid == pid) {
                total += entry.quantity;
            }
        }
        return okInt(total);
    }
    if (key == "location:map") {
        return okStr(mapGetName(mapGetCurrentMap(), gDude->elevation));
    }
    if (key == "location:tile") {
        return okInt(gDude->tile);
    }
    if (key == "location:elevation") {
        return okInt(static_cast<int>(gDude->elevation));
    }
    if (key == "location:screen") {
        return okStr(testAgentScreenName());
    }
    if (key.rfind("local:", 0) == 0) {
        // local:<script>@<instance>:<var> or local:<script>:<var>
        size_t secondColon = key.find(':', 6);
        if (secondColon == std::string::npos) {
            return fail("unsupported", "malformed local key");
        }
        std::string scope = key.substr(6, secondColon - 6);
        int varIdx = atoi(key.c_str() + secondColon + 1);
        std::string scriptName = scope;
        int wantInstance = -1;
        size_t atPos = scope.find('@');
        if (atPos != std::string::npos) {
            scriptName = scope.substr(0, atPos);
            wantInstance = atoi(scope.c_str() + atPos + 1);
        }
        for (Object* obj = objectFindFirstAtElevation(gDude->elevation); obj != nullptr; obj = objectFindNextAtElevation()) {
            if (obj->sid == -1) continue;
            if (wantInstance >= 0 && obj->id != wantInstance) continue;
            Script* scr = nullptr;
            if (scriptGetScript(obj->sid, &scr) != 0 || scr == nullptr) continue;
            char fname[32] = "";
            scriptsGetFileName(scr->index, fname, sizeof(fname));
            if (_stricmp(fname, scriptName.c_str()) == 0 || _stricmp(fname, (scriptName + ".int").c_str()) == 0) {
                ProgramValue pv;
                pv.opcode = VALUE_TYPE_INT;
                pv.integerValue = 0;
                if (scriptGetLocalVar(obj->sid, varIdx, pv) == 0) {
                    return okInt(pv.integerValue);
                }
                return fail("absent", "local var out of range");
            }
        }
        return fail("absent", "script instance not found on active elevation");
    }
    return fail("unsupported", "unmapped fact key");
}

static void testAgentHandleReadState(const char* command)
{
    std::vector<std::string> keys;
    std::string singleKey;
    if (!testAgentExtractJsonStringArray(command, "keys", keys)) {
        if (testAgentExtractJsonString(command, "key", singleKey)) {
            keys.push_back(singleKey);
        }
    }
    std::string line = "{\"type\":\"state\",\"ok\":true,\"revision\":" + std::to_string(gTestAgentStateRevision)
        + ",\"dropped\":" + std::to_string(gTestAgentDroppedEvents)
        + ",\"screen\":";
    testAgentAppendString(line, testAgentScreenName());
    if (gTestAgentInGame && gDude != nullptr) {
        line += ",\"map\":";
        testAgentAppendString(line, mapGetName(mapGetCurrentMap(), gDude->elevation));
    }
    line += ",\"entries\":{";
    for (size_t i = 0; i < keys.size(); i++) {
        if (i != 0) line += ",";
        std::string rawVal;
        std::string entryJson = testAgentReadFactJson(keys[i], &rawVal);
        if (!rawVal.empty()) {
            gTestAgentLastSnapshot[keys[i]] = rawVal;
        }
        testAgentAppendString(line, keys[i].c_str());
        line += ":" + entryJson;
    }
    line += "}}\n";
    testAgentSend(line.c_str());
}

static void testAgentHandleStateDelta(const char* command)
{
    std::vector<std::string> keys;
    testAgentExtractJsonStringArray(command, "keys", keys);
    int sinceRev = 0;
    testAgentExtractJsonInt(command, "since", sinceRev);
    std::string line = "{\"type\":\"state_delta\",\"ok\":true,\"fromRevision\":" + std::to_string(sinceRev)
        + ",\"revision\":" + std::to_string(gTestAgentStateRevision)
        + ",\"dropped\":" + std::to_string(gTestAgentDroppedEvents)
        + ",\"changed\":{";
    bool firstChanged = true;
    std::string entriesJson = "{";
    for (size_t i = 0; i < keys.size(); i++) {
        if (i != 0) entriesJson += ",";
        std::string rawVal;
        std::string entryJson = testAgentReadFactJson(keys[i], &rawVal);
        testAgentAppendString(entriesJson, keys[i].c_str());
        entriesJson += ":" + entryJson;
        if (!rawVal.empty()) {
            auto it = gTestAgentLastSnapshot.find(keys[i]);
            if (it == gTestAgentLastSnapshot.end() || it->second != rawVal) {
                if (!firstChanged) line += ",";
                firstChanged = false;
                testAgentAppendString(line, keys[i].c_str());
                line += ":{\"before\":" + (it == gTestAgentLastSnapshot.end() ? std::string("null") : it->second)
                    + ",\"after\":" + rawVal + "}";
                gTestAgentLastSnapshot[keys[i]] = rawVal;
            }
        }
    }
    entriesJson += "}";
    line += "},\"entries\":" + entriesJson + "}\n";
    testAgentSend(line.c_str());
}

static void testAgentHandleListActions(const char* command)
{
    if (!gTestAgentInGame || gDude == nullptr) {
        testAgentSend("{\"type\":\"actions\",\"ok\":false,\"reason\":\"not_in_game\"}\n");
        return;
    }
    int radius = kObserveRadius;
    testAgentExtractJsonInt(command, "radius", radius);

    std::string line = "{\"type\":\"actions\",\"ok\":true,\"revision\":" + std::to_string(gTestAgentStateRevision)
        + ",\"screen\":";
    testAgentAppendString(line, testAgentScreenName());
    line += ",\"map\":";
    testAgentAppendString(line, mapGetName(mapGetCurrentMap(), gDude->elevation));
    line += ",\"dialogOptions\":[";
    if (gameDialogIsAwaitingChoice()) {
        for (int idx = 0; idx < gameDialogGetOptionCount(); idx++) {
            if (idx != 0) line += ",";
            line += "{\"id\":" + std::to_string(idx + 1) + ",\"key\":" + std::to_string('1' + idx) + ",\"text\":";
            testAgentAppendString(line, gameDialogGetOptionText(idx));
            line += "}";
        }
    }
    line += "],\"targets\":[";
    bool first = true;
    int count = 0;
    for (Object* obj = objectFindFirstAtElevation(gDude->elevation); obj != nullptr && count < 64; obj = objectFindNextAtElevation()) {
        if (obj == gDude) continue;
        const char* kind = testAgentObjectKind(obj);
        bool isExit = FrmId(obj).objectType() == OBJ_TYPE_MISC && isExitGridAt(obj->tile, gDude->elevation);
        if (kind == nullptr && !isExit) continue;
        int dist = tileDistanceBetween(gDude->tile, obj->tile);
        if (dist > radius) continue;
        if (!first) line += ",";
        first = false;
        count++;
        line += "{\"id\":" + std::to_string(obj->id) + ",\"kind\":";
        testAgentAppendString(line, isExit ? "exit" : kind);
        line += ",\"name\":";
        testAgentAppendString(line, objectGetName(obj));
        line += ",\"tile\":" + std::to_string(obj->tile);
        if (obj->sid != -1) {
            Script* scr = nullptr;
            if (scriptGetScript(obj->sid, &scr) == 0 && scr != nullptr) {
                line += ",\"sid\":" + std::to_string(scr->index + 1);
            }
        }
        int steps = testAgentStepsTo(obj, dist);
        line += ",\"steps\":" + std::to_string(steps);
        int px = 0;
        int py = 0;
        if (testAgentFindClickPoint(obj, &px, &py)) {
            testAgentAppendPoint(line, px, py);
        }
        line += "}";
    }
    line += "]}\n";
    testAgentSend(line.c_str());
}

static void testAgentHandlePathQuery(const char* command)
{
    if (!gTestAgentInGame || gDude == nullptr) {
        testAgentSend("{\"type\":\"path\",\"ok\":false,\"reason\":\"not_in_game\"}\n");
        return;
    }
    int tile = -1;
    if (!testAgentExtractJsonInt(command, "tile", tile) || tile < 0) {
        testAgentSend("{\"type\":\"path\",\"ok\":false,\"reason\":\"missing_tile\"}\n");
        return;
    }
    int len = _make_path(gDude, gDude->tile, tile, nullptr, 0);
    bool reachable = (gDude->tile == tile) || len > 0;
    int steps = gDude->tile == tile ? 0 : (len > 0 ? len : -1);
    int ap = steps > 0 ? critterGetMovementPointCostAdjustedForCrippledLegs(gDude, steps) : 0;
    std::string line = "{\"type\":\"path\",\"ok\":true,\"tile\":" + std::to_string(tile)
        + ",\"reachable\":" + (reachable ? "true" : "false")
        + ",\"steps\":" + std::to_string(steps)
        + ",\"ap\":" + std::to_string(ap) + "}\n";
    testAgentSend(line.c_str());
}

static void testAgentHandlePerformAction(const char* command)
{
    int expectedRev = -1;
    if (testAgentExtractJsonInt(command, "expectedRevision", expectedRev) && expectedRev != gTestAgentStateRevision) {
        std::string line = "{\"type\":\"action_result\",\"ok\":false,\"refused\":true,\"reason\":\"stale_revision\",\"revision\":"
            + std::to_string(gTestAgentStateRevision) + "}\n";
        testAgentSend(line.c_str());
        return;
    }
    std::string verb;
    if (!testAgentExtractJsonString(command, "verb", verb)) {
        testAgentSend("{\"type\":\"action_result\",\"ok\":false,\"refused\":true,\"reason\":\"missing_verb\"}\n");
        return;
    }
    if (verb == "dialog_option") {
        int option = 0;
        if (!gameDialogIsAwaitingChoice() || !testAgentExtractJsonInt(command, "option", option)
            || option < 1 || option > gameDialogGetOptionCount()) {
            testAgentSend("{\"type\":\"action_result\",\"ok\":false,\"refused\":true,\"reason\":\"invalid_dialog_option\"}\n");
            return;
        }
        enqueueInputEvent('1' + (option - 1));
        gTestAgentStateRevision++;
        std::string line = "{\"type\":\"action_result\",\"ok\":true,\"accepted\":true,\"revision\":"
            + std::to_string(gTestAgentStateRevision) + "}\n";
        testAgentSend(line.c_str());
        return;
    }
    if (verb == "key") {
        int code = 0;
        if (!testAgentExtractJsonInt(command, "code", code)) {
            testAgentSend("{\"type\":\"action_result\",\"ok\":false,\"refused\":true,\"reason\":\"missing_code\"}\n");
            return;
        }
        enqueueInputEvent(code);
        std::string line = "{\"type\":\"action_result\",\"ok\":true,\"accepted\":true,\"revision\":"
            + std::to_string(gTestAgentStateRevision) + "}\n";
        testAgentSend(line.c_str());
        return;
    }
    if (verb == "wait") {
        std::string line = "{\"type\":\"action_result\",\"ok\":true,\"accepted\":true,\"revision\":"
            + std::to_string(gTestAgentStateRevision) + "}\n";
        testAgentSend(line.c_str());
        return;
    }
    testAgentSend("{\"type\":\"action_result\",\"ok\":false,\"refused\":true,\"reason\":\"unsupported_verb\"}\n");
}

static void testAgentHandleCommand(const char* command)
{
    int code;
    if (sscanf(command, "{\"cmd\":\"key\",\"code\":%d}", &code) == 1) {
        enqueueInputEvent(code);
        return;
    }

    if (strcmp(command, "{\"cmd\":\"observe\"}") == 0) {
        testAgentObserve(kObserveRadius);
        return;
    }

    int radius;
    if (sscanf(command, "{\"cmd\":\"observe\",\"radius\":%d}", &radius) == 1) {
        testAgentObserve(radius);
        return;
    }

    char mapName[64];
    int targetTile;
    int targetElevation;
    if (sscanf(command, "{\"cmd\":\"teleport\",\"map\":\"%63[^\"]\",\"tile\":%d,\"elevation\":%d}", mapName, &targetTile, &targetElevation) == 3) {
        testAgentSend(testAgentTeleport(mapName, targetTile, targetElevation)
                ? "{\"type\":\"teleport\",\"ok\":true}\n"
                : "{\"type\":\"teleport\",\"ok\":false}\n");
        return;
    }

    int pointTile;
    int beside;
    if (sscanf(command, "{\"cmd\":\"point\",\"tile\":%d,\"beside\":%d}", &pointTile, &beside) == 2) {
        testAgentSendPoint(pointTile, beside != 0);
        return;
    }

    int percent;
    if (sscanf(command, "{\"cmd\":\"speed\",\"percent\":%d}", &percent) == 1) {
        testAgentSetSpeed(percent);
        testAgentSend("{\"type\":\"speed\"}\n");
        return;
    }

    int towardTile;
    if (sscanf(command, "{\"cmd\":\"toward\",\"tile\":%d}", &towardTile) == 1) {
        testAgentSendToward(towardTile);
        return;
    }

    int slot;
    if (sscanf(command, "{\"cmd\":\"slot\",\"slot\":%d}", &slot) == 1) {
        lsgSetQuickSlot(std::clamp(slot, 0, 9));
        testAgentSend("{\"type\":\"slot\"}\n");
        return;
    }

    int manual;
    if (sscanf(command, "{\"cmd\":\"control\",\"manual\":%d}", &manual) == 1) {
        gTestAgentManual = manual != 0;
        gTestAgentMouse.leftButton = false;
        gTestAgentMouse.rightButton = false;
        if (gTestAgentManual) {
            if (gTestAgentWindow != nullptr) {
                SetWindowLongPtrA(gTestAgentWindow, GWL_EXSTYLE, GetWindowLongPtrA(gTestAgentWindow, GWL_EXSTYLE) & ~WS_EX_NOACTIVATE);
                // Raise above other windows without keeping it topmost.
                SetWindowPos(gTestAgentWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
                SetWindowPos(gTestAgentWindow, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
                SetForegroundWindow(gTestAgentWindow);
            }
        } else {
            // Focus events are ignored again, so do not stay paused or locked.
            gProgramIsActive = true;
            audioEngineResume();
        }
        mouseDeviceInitMode();
        testAgentSend(gTestAgentManual ? "{\"type\":\"control\",\"manual\":true}\n" : "{\"type\":\"control\",\"manual\":false}\n");
        return;
    }

    if (strcmp(command, "{\"cmd\":\"loaded\"}") == 0) {
        // From here the user may click the window to the front.
        if (gTestAgentWindow != nullptr) {
            SetWindowLongPtrA(gTestAgentWindow, GWL_EXSTYLE, GetWindowLongPtrA(gTestAgentWindow, GWL_EXSTYLE) & ~WS_EX_NOACTIVATE);
        }
        testAgentSend("{\"type\":\"loaded\"}\n");
        return;
    }

    // Scrolls the view, as far as the map allows.
    int center;
    if (sscanf(command, "{\"cmd\":\"center\",\"tile\":%d}", &center) == 1) {
        bool moved = gTestAgentInGame && tileSetCenter(center, TILE_SET_CENTER_REFRESH_WINDOW) == 0;
        testAgentSend(moved ? "{\"type\":\"center\",\"ok\":true}\n" : "{\"type\":\"center\",\"ok\":false}\n");
        return;
    }

    int x;
    int y;
    int leftButton;
    int rightButton;
    if (sscanf(command, "{\"cmd\":\"mouse\",\"x\":%d,\"y\":%d,\"left\":%d,\"right\":%d}", &x, &y, &leftButton, &rightButton) == 4) {
        gTestAgentMouse = { x, y, leftButton != 0, rightButton != 0 };
        return;
    }

    char button[8];
    if (sscanf(command, "{\"cmd\":\"click\",\"x\":%d,\"y\":%d,\"button\":\"%7[a-z]\"}", &x, &y, button) == 3) {
        if (mouseDeviceUsesRelativeMode() || gTestAgentActionPhase != TestAgentActionPhase::None) {
            testAgentSend("{\"type\":\"error\",\"message\":\"click needs windowed mode and no action running\"}\n");
            return;
        }

        gTestAgentMouse = { x, y, false, false };
        gTestAgentSpeedPause.emplace();
        gTestAgentActionStartTile = gTestAgentInGame ? gDude->tile : -1;
        gTestAgentActionRightButton = strcmp(button, "right") == 0;
        testAgentStartPhase(TestAgentActionPhase::Move);
        return;
    }

    char screenshot[260];
    if (sscanf(command, "{\"cmd\":\"screenshot\",\"file\":\"%259[^\"]\"}", screenshot) == 1) {
        gTestAgentScreenshotFile = screenshot;
        takeScreenshot(testAgentWritePng);
        testAgentSend("{\"type\":\"screenshot-done\"}\n");
        return;
    }

    if (strcmp(command, "{\"cmd\":\"crash\"}") == 0) {
        *static_cast<volatile int*>(nullptr) = 0;
    }

    if (strcmp(command, "{\"cmd\":\"hello\"}") == 0) {
        testAgentSend("{\"type\":\"hello\",\"version\":3,\"capabilities\":[\"gvar\",\"mvar\",\"stat\",\"skill\",\"perk\",\"traits\",\"seed_rng\",\"read_state\",\"state_delta\",\"trace_branch\",\"list_actions\",\"path_query\",\"perform_action\"]}\n");
        return;
    }

    if (strstr(command, "\"cmd\":\"read_state\"") != nullptr) {
        testAgentHandleReadState(command);
        return;
    }

    if (strstr(command, "\"cmd\":\"state_delta\"") != nullptr) {
        testAgentHandleStateDelta(command);
        return;
    }

    if (strstr(command, "\"cmd\":\"trace_branch\"") != nullptr) {
        bool enabled = true;
        bool reset = false;
        testAgentExtractJsonBool(command, "enabled", enabled);
        testAgentExtractJsonBool(command, "reset", reset);
        if (reset || (enabled && !gTestAgentTraceBranches)) {
            gTestAgentSeenBranches.clear();
        }
        gTestAgentTraceBranches = enabled;
        std::string out = std::string("{\"type\":\"trace_branch\",\"enabled\":") + (enabled ? "true" : "false")
            + ",\"edges\":" + std::to_string(gTestAgentSeenBranches.size())
            + ",\"dropped\":" + std::to_string(gTestAgentDroppedEvents) + ",\"ok\":true}\n";
        testAgentSend(out.c_str());
        return;
    }

    if (strstr(command, "\"cmd\":\"list_actions\"") != nullptr) {
        testAgentHandleListActions(command);
        return;
    }

    if (strstr(command, "\"cmd\":\"path_query\"") != nullptr) {
        testAgentHandlePathQuery(command);
        return;
    }

    if (strstr(command, "\"cmd\":\"perform_action\"") != nullptr) {
        testAgentHandlePerformAction(command);
        return;
    }

    int varId;
    int varVal;
    if (sscanf(command, "{\"cmd\":\"get_gvar\",\"id\":%d}", &varId) == 1) {
        char out[128];
        snprintf(out, sizeof(out), "{\"type\":\"gvar\",\"id\":%d,\"value\":%d}\n", varId, gameGetGlobalVar(static_cast<GameGlobalVar>(varId)));
        testAgentSend(out);
        return;
    }

    if (sscanf(command, "{\"cmd\":\"set_gvar\",\"id\":%d,\"value\":%d}", &varId, &varVal) == 2) {
        bool ok = gameSetGlobalVar(static_cast<GameGlobalVar>(varId), varVal) == 0;
        char out[128];
        snprintf(out, sizeof(out), "{\"type\":\"gvar\",\"id\":%d,\"value\":%d,\"ok\":%s}\n", varId, varVal, ok ? "true" : "false");
        testAgentSend(out);
        return;
    }

    if (sscanf(command, "{\"cmd\":\"get_mvar\",\"id\":%d}", &varId) == 1) {
        ProgramValue pv;
        pv.opcode = VALUE_TYPE_INT;
        pv.integerValue = 0;
        bool ok = gTestAgentInGame && mapGetGlobalVar(varId, pv) == 0;
        char out[128];
        snprintf(out, sizeof(out), "{\"type\":\"mvar\",\"id\":%d,\"value\":%d,\"ok\":%s}\n", varId, pv.integerValue, ok ? "true" : "false");
        testAgentSend(out);
        return;
    }

    if (sscanf(command, "{\"cmd\":\"set_mvar\",\"id\":%d,\"value\":%d}", &varId, &varVal) == 2) {
        ProgramValue pv;
        pv.opcode = VALUE_TYPE_INT;
        pv.integerValue = varVal;
        bool ok = gTestAgentInGame && mapSetGlobalVar(varId, pv) == 0;
        char out[128];
        snprintf(out, sizeof(out), "{\"type\":\"mvar\",\"id\":%d,\"value\":%d,\"ok\":%s}\n", varId, varVal, ok ? "true" : "false");
        testAgentSend(out);
        return;
    }

    int statId;
    int statVal;
    if (sscanf(command, "{\"cmd\":\"get_stat\",\"stat\":%d}", &statId) == 1) {
        bool ok = gTestAgentInGame && gDude != nullptr && statId >= 0 && statId < STAT_COUNT;
        int val = ok ? critterGetStat(gDude, static_cast<Stat>(statId)) : 0;
        int base = ok ? critterGetBaseStat(gDude, static_cast<Stat>(statId)) : 0;
        char out[160];
        snprintf(out, sizeof(out), "{\"type\":\"stat\",\"stat\":%d,\"value\":%d,\"base\":%d,\"ok\":%s}\n", statId, val, base, ok ? "true" : "false");
        testAgentSend(out);
        return;
    }

    if (sscanf(command, "{\"cmd\":\"set_stat\",\"stat\":%d,\"value\":%d}", &statId, &statVal) == 2) {
        bool ok = gTestAgentInGame && gDude != nullptr && statId >= 0 && statId < STAT_COUNT
            && critterSetBaseStat(gDude, static_cast<Stat>(statId), statVal) == 0;
        char out[128];
        snprintf(out, sizeof(out), "{\"type\":\"stat\",\"stat\":%d,\"value\":%d,\"ok\":%s}\n", statId, statVal, ok ? "true" : "false");
        testAgentSend(out);
        return;
    }

    if (strcmp(command, "{\"cmd\":\"editor\"}") == 0) {
        if (!gTestAgentInGame || gDude == nullptr) {
            testAgentSend("{\"type\":\"editor\",\"ok\":false}\n");
            return;
        }
        CharacterEditorView view = characterEditorView();
        std::string out = "{\"type\":\"editor\",\"ok\":true";
        out += view.open ? ",\"open\":true" : ",\"open\":false";
        out += view.creation ? ",\"creation\":true" : ",\"creation\":false";
        out += view.perkDialog ? ",\"perkDialog\":true" : ",\"perkDialog\":false";
        out += ",\"unspent\":" + std::to_string(view.unspent);
        out += ",\"level\":" + std::to_string(view.level);
        out += ",\"owed\":" + std::to_string(view.owed);
        out += view.levelUp ? ",\"levelUp\":true" : ",\"levelUp\":false";
        out += ",\"options\":[";
        for (size_t index = 0; index < view.options.size(); index++) {
            if (index != 0) {
                out += ",";
            }
            out += std::to_string(view.options[index]);
        }
        out += "]";
        if (view.current < 0) {
            out += ",\"current\":null";
        } else {
            out += ",\"current\":" + std::to_string(view.current);
        }
        out += "}\n";
        testAgentSend(out.c_str());
        return;
    }

    int skillId;
    if (sscanf(command, "{\"cmd\":\"skill_add\",\"skill\":%d}", &skillId) == 1) {
        CharacterEditorView view = gTestAgentInGame && gDude != nullptr ? characterEditorView() : CharacterEditorView {};
        bool allowed = gTestAgentInGame && gDude != nullptr && view.open && !view.creation && !view.perkDialog;
        int code = -1;
        int value = 0;
        int unspent = view.unspent;
        if (allowed) {
            code = skillAdd(gDude, static_cast<Skill>(skillId));
            value = skillIsValid(skillId) ? skillGetValue(gDude, static_cast<Skill>(skillId)) : 0;
            unspent = pcGetStat(PC_STAT_UNSPENT_SKILL_POINTS);
        }
        char out[192];
        snprintf(out, sizeof(out), "{\"type\":\"skill_add\",\"ok\":%s,\"code\":%d,\"value\":%d,\"unspent\":%d}\n", (allowed && code == 0) ? "true" : "false", code, value, unspent);
        testAgentSend(out);
        return;
    }

    if (sscanf(command, "{\"cmd\":\"get_skill\",\"skill\":%d}", &skillId) == 1) {
        bool ok = gTestAgentInGame && gDude != nullptr && skillId >= 0 && skillId < SKILL_COUNT;
        int val = ok ? skillGetValue(gDude, static_cast<Skill>(skillId)) : 0;
        char out[128];
        snprintf(out, sizeof(out), "{\"type\":\"skill\",\"skill\":%d,\"value\":%d,\"ok\":%s}\n", skillId, val, ok ? "true" : "false");
        testAgentSend(out);
        return;
    }

    int perkId;
    if (sscanf(command, "{\"cmd\":\"get_perk\",\"perk\":%d}", &perkId) == 1) {
        bool ok = gTestAgentInGame && gDude != nullptr && perkId >= 0;
        int rank = ok ? perkGetRank(gDude, static_cast<Perk>(perkId)) : 0;
        char out[128];
        snprintf(out, sizeof(out), "{\"type\":\"perk\",\"perk\":%d,\"rank\":%d,\"ok\":%s}\n", perkId, rank, ok ? "true" : "false");
        testAgentSend(out);
        return;
    }

    if (strcmp(command, "{\"cmd\":\"get_traits\"}") == 0) {
        Trait t1 = static_cast<Trait>(-1);
        Trait t2 = static_cast<Trait>(-1);
        traitsGetSelected(&t1, &t2);
        char out[128];
        snprintf(out, sizeof(out), "{\"type\":\"traits\",\"trait1\":%d,\"trait2\":%d}\n", static_cast<int>(t1), static_cast<int>(t2));
        testAgentSend(out);
        return;
    }

    int trait1;
    int trait2;
    if (sscanf(command, "{\"cmd\":\"set_traits\",\"trait1\":%d,\"trait2\":%d}", &trait1, &trait2) == 2) {
        traitsSetSelected(static_cast<Trait>(trait1), static_cast<Trait>(trait2));
        char out[128];
        snprintf(out, sizeof(out), "{\"type\":\"traits\",\"trait1\":%d,\"trait2\":%d,\"ok\":true}\n", trait1, trait2);
        testAgentSend(out);
        return;
    }

    int rngSeed;
    if (sscanf(command, "{\"cmd\":\"seed_rng\",\"seed\":%d}", &rngSeed) == 1) {
        randomSeedPrerandom(rngSeed);
        char out[128];
        snprintf(out, sizeof(out), "{\"type\":\"seed_rng\",\"seed\":%d,\"ok\":true}\n", rngSeed);
        testAgentSend(out);
        return;
    }

    char file[260];
    if (sscanf(command, "{\"cmd\":\"eval\",\"file\":\"%259[^\"]\"}", file) == 1) {
        testAgentSend(testAgentRunScript(file)
                ? "{\"type\":\"eval-done\",\"ran\":true}\n"
                : "{\"type\":\"eval-done\",\"ran\":false}\n");
        return;
    }

    testAgentSend("{\"type\":\"error\",\"message\":\"unknown command\"}\n");
}

static void testAgentReceive()
{
    static char buffer[4096];
    static int length = 0;

    if (gTestAgentSocket == INVALID_SOCKET) {
        return;
    }

    int received = recv(gTestAgentSocket, buffer + length, static_cast<int>(sizeof(buffer)) - 1 - length, 0);
    if (received == 0) {
        testAgentClose();
        return;
    }

    if (received < 0) {
        // Nothing to read yet.
        return;
    }

    length += received;
    buffer[length] = '\0';

    char* start = buffer;
    for (char* end = strchr(start, '\n'); end != nullptr; end = strchr(start, '\n')) {
        *end = '\0';
        testAgentHandleCommand(start);
        start = end + 1;
    }

    length = static_cast<int>(buffer + length - start);
    memmove(buffer, start, length);
    if (length == static_cast<int>(sizeof(buffer)) - 1) {
        // A line this long is not a command.
        length = 0;
    }
}

static void testAgentTick()
{
    testAgentReceive();
    testAgentAdvanceAction();
    testAgentReportDialog();

    const char* screen = testAgentScreenName();
    Uint32 now = SDL_GetTicks();
    if (screen == gTestAgentLastScreen && now - gTestAgentLastHeartbeat < kHeartbeatIntervalMs) {
        return;
    }

    // Any key ends a movie.
    if (!gTestAgentManual && screen != gTestAgentLastScreen && gameMovieIsPlaying()) {
        enqueueInputEvent(KEY_ESCAPE);
    }

    gTestAgentLastScreen = screen;
    gTestAgentLastHeartbeat = now;

    char line[128];
    snprintf(line, sizeof(line), "{\"type\":\"heartbeat\",\"screen\":\"%s\",\"ms\":%u}\n", screen, static_cast<unsigned int>(now));
    testAgentSend(line);
}

static bool testAgentConnect(int port)
{
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        return false;
    }

    gTestAgentSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (gTestAgentSocket == INVALID_SOCKET) {
        WSACleanup();
        return false;
    }

    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(static_cast<u_short>(port));

    u_long nonBlocking = 1;
    if (connect(gTestAgentSocket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0
        || ioctlsocket(gTestAgentSocket, FIONBIO, &nonBlocking) != 0) {
        testAgentClose();
        return false;
    }

    return true;
}

void testAgentInit()
{
    if (!testAgentIsActive()) {
        return;
    }

    if (!testAgentConnect(gTestAgentPort)) {
        // A test run without a driver is useless, so fail loudly.
        debugPrint("TEST AGENT: cannot connect to port %d\n", gTestAgentPort);
        exit(EXIT_FAILURE);
    }

    settings.ui.skip_opening_movies = 2;
    gTestAgentMouse = { screenGetWidth() / 2, screenGetHeight() / 2, false, false };
    SetUnhandledExceptionFilter(testAgentCrashFilter);

    testAgentSend("{\"type\":\"hello\",\"protocol\":1}\n");
    tickersAdd(testAgentTick);
}

void testAgentExit()
{
    testAgentSendScriptErrorSummary();
    testAgentClose();
}

#else

void testAgentInit()
{
}

void testAgentExit()
{
}

bool testAgentHandleDebugMessage(const char* message)
{
    return false;
}

void testAgentGetMouse(int* x, int* y, bool* leftButton, bool* rightButton)
{
    *x = 0;
    *y = 0;
    *leftButton = false;
    *rightButton = false;
}

void testAgentHandleDebugLog(const char* message)
{
}

void testAgentHandleFloatingText(const Object* speaker, const char* text)
{
}

void testAgentHandlePopup(const char* title, const char** body, int bodyLength)
{
}

void testAgentHandleScriptProc(const Object* owner, int proc, int scriptIndex)
{
}

bool testAgentHidesWindow()
{
    return false;
}

void testAgentShowWindow(SDL_Window* window)
{
    SDL_ShowWindow(window);
}

void testAgentHandleAttack(const Attack* attack)
{
}

void testAgentHandleFlee(const Object* critter)
{
}

void testAgentHandleCombat(bool starting, Object* const* combatants, int count)
{
}

void testAgentHandleDoor(const Object* door, bool open)
{
}

void testAgentHandleGlobalVar(int variable, int from, int to)
{
}

void testAgentHandleScriptError(const char* message)
{
}

void testAgentHandleBranch(const Program* program, int offset, bool taken)
{
}

void testAgentHandleHook(int hookType, int scriptCount, const char* argsJson, const char* returnsJson)
{
}

void testAgentHandleMonitorMessage(const char* message)
{
}

#endif

} // namespace fallout
