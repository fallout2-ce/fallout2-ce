// clang++ -std=c++17 -Isrc -I/opt/homebrew/include/SDL2 -Ithird_party/lodepng
//   -ffunction-sections -fdata-sections tests/arroyo_events_test.cc
//   -Wl,-dead_strip -o /tmp/arroyo_events_test && /tmp/arroyo_events_test
//
// GVAR 7 (GVAR_ENEMY_ARROYO) ends the game at the next check, unless ddraw.ini
// sets [Misc] DisableArroyoEvents.
#include "../src/scripts.cc"

#include <cassert>
#include <cstdio>

static int disableArroyoEvents;

namespace fallout {
bool gSfallConfigInitialized = true;
Config gSfallConfig;
GameQuitRequest _game_user_wants_to_quit {};
bool configGetInt(Config*, const char*, const char*, int* valuePtr)
{
    *valuePtr = disableArroyoEvents;
    return true;
}
int gameGetGlobalVar(GameGlobalVar var) { return var == GVAR_ENEMY_ARROYO ? 1 : 0; }
bool gameMovieIsSeen(GameMovie) { return true; }
void tileWindowRefresh() { }
// Linked but never reached: the failure movie counts as seen.
int gameMoviePlay(GameMovie, GameMovieFlags) { return 0; }
int gameSetGlobalVar(GameGlobalVar, int) { return 0; }
void windowHide(int) { }
void windowShow(int) { }
bool wmAreaSetVisibleState(City, CityState, bool) { return true; }
bool wmAreaMarkVisitedState(City, VisitedState) { return true; }
} // namespace fallout

int main()
{
    using namespace fallout;

    GameMovie movie = MOVIE_INVALID;
    disableArroyoEvents = 1;
    _scriptsCheckGameEvents(&movie, -1);
    assert(static_cast<int>(_game_user_wants_to_quit) == 0 && movie == MOVIE_INVALID);

    disableArroyoEvents = 0;
    _scriptsCheckGameEvents(&movie, -1);
    assert(static_cast<int>(_game_user_wants_to_quit) == 2);
    puts("arroyo events: all checks passed");
}
