#include "game.h"
#include "game_vars.h"
#include "platform/git_version.h"

#include <stdio.h>
#include <string.h>

#include "actions.h"
#include "animation.h"
#include "art.h"
#include "automap.h"
#include "character_editor.h"
#include "character_selector.h"
#include "color.h"
#include "combat.h"
#include "combat_ai.h"
#include "content_config.h"
#include "critter.h"
#include "cycle.h"
#include "db.h"
#include "dbox.h"
#include "debug.h"
#include "display_monitor.h"
#include "draw.h"
#include "endgame.h"
#include "font_manager.h"
#include "game.h"
#include "game_dialog.h"
#include "game_memory.h"
#include "game_mouse.h"
#include "game_movie.h"
#include "game_sound.h"
#include "game_speed.h"
#include "input.h"
#include "interface.h"
#include "inventory.h"
#include "item.h"
#include "kb.h"
#include "loadsave.h"
#include "map.h"
#include "memory.h"
#include "mouse.h"
#include "movie.h"
#include "movie_effect.h"
#include "object.h"
#include "options.h"
#include "palette.h"
#include "party_member.h"
#include "perk.h"
#include "pipboy.h"
#include "platform_compat.h"
#include "preferences.h"
#include "proto.h"
#include "queue.h"
#include "random.h"
#include "scheduler.h"
#include "scripts.h"
#include "settings.h"
#include "sfall_arrays.h"
#include "sfall_callbacks.h"
#include "sfall_config.h"
#include "sfall_ext.h"
#include "sfall_global_scripts.h"
#include "sfall_global_vars.h"
#include "sfall_ini.h"
#include "sfall_lists.h"
#include "sfall_script_hooks.h"
#include "skill.h"
#include "skilldex.h"
#include "stat.h"
#include "string_utils.h"
#include "svga.h"
#include "text_font.h"
#include "tile.h"
#include "trait.h"
#include "version.h"
#include "win32.h"
#include "window.h"
#include "window_manager.h"
#include "worldmap.h"

#if __APPLE__
#include <TargetConditionals.h>
#endif

namespace fallout {

#define SPLASH_WIDTH (640)
#define SPLASH_HEIGHT (480)
#define SPLASH_COUNT (10)

static int gameTakeScreenshot(int width, int height, unsigned char* buffer, unsigned char* palette);
static void gameFreeGlobalVars();
static bool tryLoadBaseCEModAtPath(const char* path, bool* found, bool* openFailed);
static int gameDbInit();
static void showSplash();

inline constexpr char kBaseModPath[] = "ce.dat";

// 0x501C9C aGame_0
static char _aGame_0[] = "game\\";

// 0x5020B8 aDec11199816543
static char _aBuildDate[] = _BUILD_DATE;
static char _aBuildHash[] = _BUILD_HASH;

// 0x5186B4 game_ui_disabled
static bool gGameUiDisabled = false;

// 0x5186B8 game_state_cur
static GameState gGameState = GameState::Normal;

// 0x5186BC game_in_mapper
static bool gIsMapper = false;

// 0x5186C0 game_global_vars
int* gGameGlobalVars = nullptr;

// 0x5186C4 num_game_global_vars
int gGameGlobalVarsLength = 0;

// 0x5186C8 msg_path
const char* gGameMsgPath = _aGame_0;

// 0x5186CC game_user_wants_to_quit
GameQuitRequest _game_user_wants_to_quit = GAME_QUIT_REQUEST_NONE;

// misc.msg
//
// 0x58E940 misc_message_file
MessageList gMiscMessageList;

// CE: Texts CE adds (ce.msg). The ones missing in a translation are shown in
// English, as the code has them.
MessageList gCeMessageList;

bool gGameLoaded = false;

// CE: Sonora folks like to store objects in global variables.
static void** gGameGlobalPointers = nullptr;

// 0x442580
int gameInitWithOptions(const char* windowTitle, bool isMapper, int font, WindowManagerInitFlags flags, int argc, char** argv)
{
    char path[COMPAT_MAX_PATH];

    if (gameMemoryInit() == -1) {
        return -1;
    }

    // Sfall config should be initialized before game config, since it can
    // override it's file name.
    sfallConfigInit(argc, argv);

    // SFALL: Execute all code that should be executed BEFORE game init
    sfallOnBeforeGameInit();

    settingsInit(isMapper, argc, argv);

    debugModeInit(settings.debug.mode.c_str());

    gIsMapper = isMapper;

    if (gameDbInit() == -1) {
        settingsExit(false);
        sfallConfigExit();
        return -1;
    }

    // Content config reads from the VFS, so it must be initialized after gameDbInit.
    contentConfigInit();

    // Message list repository is considered a specialized file manager, so
    // it should be initialized early in the process.
    messageListRepositoryInit();

    programWindowSetTitle(windowTitle);

    const char* visibleWindowTitle = windowTitle;
    char versionWindowTitle[256];
    if (settings.screen.windowed == WindowMode::Windowed) {
        char* configuredWindowTitle = nullptr;
        configGetString(&gContentConfig, CONTENT_CONFIG_MISC_SECTION, "window_title", &configuredWindowTitle, "");
        if (configuredWindowTitle != nullptr && configuredWindowTitle[0] != '\0') {
            visibleWindowTitle = configuredWindowTitle;
        } else {
            versionGetVersion(versionWindowTitle, sizeof(versionWindowTitle));
            visibleWindowTitle = versionWindowTitle;
        }
    }

    programWindowSetTitle(visibleWindowTitle);
    windowInit(1, flags);
    paletteInit();

    // SFALL: Execute all code that should be executed ON game init
    sfallOnGameInit();

    const char* language = settings.system.language.c_str();
    if (compat_stricmp(language, FRENCH) == 0) {
        keyboardSetLayout(KEYBOARD_LAYOUT_FRENCH);
    } else if (compat_stricmp(language, GERMAN) == 0) {
        keyboardSetLayout(KEYBOARD_LAYOUT_GERMAN);
    } else if (compat_stricmp(language, ITALIAN) == 0) {
        keyboardSetLayout(KEYBOARD_LAYOUT_ITALIAN);
    } else if (compat_stricmp(language, SPANISH) == 0) {
        keyboardSetLayout(KEYBOARD_LAYOUT_SPANISH);
    }

    // SFALL: Allow to skip splash screen
    int skipOpeningMovies = settings.ui.skip_opening_movies;

    // load preferences before Splash screen to get proper brightness
    if (_init_options_menu() != 0) {
        debugPrint("Failed on init_options_menu\n");
        return -1;
    }

    debugPrint(">init_options_menu\n");

    if (!gIsMapper && skipOpeningMovies < 2) {
        showSplash();
    }

    interfaceFontsInit();
    fontManagerAdd(&gModernFontManager);
    fontSetCurrent(font);

    screenshotHandlerConfigure(KEY_F12, gameTakeScreenshot);

    tileDisable();

    randomInit();
    badwordsInit();
    skillsInit();
    statsInit();

    if (partyMembersInit() != 0) {
        debugPrint("Failed on partyMember_init\n");
        return -1;
    }

    perksInit();
    traitsInit();
    itemsInit();
    queueInit();
    critterInit();
    aiInit();
    inventoryResetDude();

    if (gameSoundInit() != 0) {
        debugPrint("Sound initialization failed.\n");
    }

    debugPrint(">gsound_init\t");

    movieInit();
    debugPrint(">initMovie\t\t");

    if (gameMoviesInit() != 0) {
        debugPrint("Failed on gmovie_init\n");
        return -1;
    }

    debugPrint(">gmovie_init\t");

    if (movieEffectsInit() != 0) {
        debugPrint("Failed on moviefx_init\n");
        return -1;
    }

    debugPrint(">moviefx_init\t");

    if (isoInit() != 0) {
        debugPrint("Failed on iso_init\n");
        return -1;
    }

    debugPrint(">iso_init\t");

    if (gameMouseInit() != 0) {
        debugPrint("Failed on gmouse_init\n");
        return -1;
    }

    debugPrint(">gmouse_init\t");

    pipboyInit();
    debugPrint(">pip_init\t\t");

    if (protoInit() != 0) {
        debugPrint("Failed on proto_init\n");
        return -1;
    }

    debugPrint(">proto_init\t");

    animationInit();
    debugPrint(">anim_init\t");

    if (scriptsInit() != 0) {
        debugPrint("Failed on scr_init\n");
        return -1;
    }

    debugPrint(">scr_init\t");

    if (gameLoadGlobalVars() != 0) {
        debugPrint("Failed on game_load_info\n");
        return -1;
    }

    debugPrint(">game_load_info\t");

    if (_scr_game_init() != 0) {
        debugPrint("Failed on scr_game_init\n");
        return -1;
    }

    debugPrint(">scr_game_init\t");

    if (wmWorldMap_init() != 0) {
        debugPrint("Failed on wmWorldMap_init\n");
        return -1;
    }

    debugPrint(">wmWorldMap_init\t");

    characterEditorInit();
    debugPrint(">CharEditInit\t");

    _InitLoadSave();
    lsgInit();
    debugPrint(">InitLoadSave\t");

    if (gameDialogInit() != 0) {
        debugPrint("Failed on gdialog_init\n");
        return -1;
    }

    debugPrint(">gdialog_init\t");

    if (combatInit() != 0) {
        debugPrint("Failed on combat_init\n");
        return -1;
    }

    debugPrint(">combat_init\t");

    if (automapInit() != 0) {
        debugPrint("Failed on automap_init\n");
        return -1;
    }

    debugPrint(">automap_init\t");

    if (!messageListInit(&gMiscMessageList)) {
        debugPrint("Failed on message_init\n");
        return -1;
    }

    debugPrint(">message_init\t");

    snprintf(path, sizeof(path), "%s%s", gGameMsgPath, "misc.msg");

    if (!messageListLoad(&gMiscMessageList, path)) {
        debugPrint("Failed on message_load\n");
        return -1;
    }

    debugPrint(">message_load\t");

    // CE: Optional, the code has the English texts.
    messageListInit(&gCeMessageList);
    snprintf(path, sizeof(path), "%s%s", gGameMsgPath, "ce.msg");
    messageListLoad(&gCeMessageList, path);

    if (scriptsDisable() != 0) {
        debugPrint("Failed on scr_disable\n");
        return -1;
    }

    debugPrint(">scr_disable\t");

    if (endgameDeathEndingInit() != 0) {
        debugPrint("Failed on endgameDeathEndingInit");
        return -1;
    }

    debugPrint(">endgameDeathEndingInit\n");

    // SFALL
    premadeCharactersInit();

    if (!sfall_gl_vars_init()) {
        debugPrint("Failed on sfall_gl_vars_init");
        return -1;
    }

    if (!sfallListsInit()) {
        debugPrint("Failed on sfallListsInit");
        return -1;
    }

    if (!sfallArraysInit()) {
        debugPrint("Failed on sfallArraysInit");
        return -1;
    }

    if (!sfall_gl_scr_init()) {
        debugPrint("Failed on sfall_gl_scr_init");
        return -1;
    }

    if (!scriptHooksInit()) {
        debugPrint("Failed on scriptHooksInit");
        return -1;
    }

    char* customConfigBasePath;
    configGetString(&gSfallConfig, SFALL_CONFIG_SCRIPTS_KEY, SFALL_CONFIG_INI_CONFIG_FOLDER, &customConfigBasePath);
    sfall_ini_set_base_path(customConfigBasePath);

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_MISC, &gMiscMessageList);

    // SFALL: Execute all code that should be executed AFTER game init
    sfallOnAfterGameInit();

    return 0;
}

// 0x442B84
void gameReset()
{
    gameSpeedGetTicks();
    tileDisable();
    paletteReset();
    randomReset();
    skillsReset();
    statsReset();
    perksReset();
    traitsReset();
    itemsReset();
    queueExit();
    animationReset();
    lsgInit();
    critterReset();
    aiReset();
    inventoryResetDude();
    gameSoundReset();

    // Flush the art cache during game loads if the target map differs from the current one.
    // This prevents memory fragmentation and avoids heavy eviction loops on the art heap.
    if (_isLoadingGame() && gMapHeader.index != mapIdBeingLoaded()) {
        artCacheFlush();
    }

    _movieStop();
    movieEffectsReset();
    gameMoviesReset();
    isoReset();
    gameMouseReset();
    // Restore Pip-Boy/appearance overrides before rebuilding the player proto.
    pipboyReset();
    protoReset();
    _scr_reset();
    gameFreeGlobalVars();
    gameLoadGlobalVars();
    scriptsReset();
    wmWorldMap_reset();
    partyMembersReset();
    characterEditorInit();
    _ResetLoadSave();
    gameDialogReset();
    combatReset();
    _game_user_wants_to_quit = GAME_QUIT_REQUEST_NONE;
    automapReset();
    _init_options_menu();

    // SFALL
    sfall_gl_vars_reset();
    sfallListsReset();
    messageListRepositoryReset();
    scriptHooksReset();
    sfallArraysReset();
    sfall_gl_scr_reset();
    sfall_ini_cache_clear();
    sfallOnGameReset();
    gGameLoaded = false;
    gameSpeedReset();
}

// 0x442C34
void gameExit()
{
    debugPrint("\nGame Exit\n");

    sfallOnGameModeChange(1, GameMode::getCurrentGameMode());

    // SFALL
    scriptHooksExit();
    sfall_gl_scr_exit();
    sfallArraysExit();
    sfallListsExit();
    sfall_gl_vars_exit();
    premadeCharactersExit();
    sfallOnGameExit();

    tileDisable();
    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_MISC, nullptr);
    messageListFree(&gMiscMessageList);
    messageListFree(&gCeMessageList);
    combatExit();
    gameDialogExit();
    _scr_game_exit();

    // NOTE: Uninline.
    gameFreeGlobalVars();

    sfallOnBeforeGameClose();
    scriptsExit();
    animationExit();
    protoExit();
    gameMouseExit();
    isoExit();
    movieEffectsExit();
    movieExit();
    gameSoundExit();
    aiExit();
    critterExit();
    itemsExit();
    queueExit();
    perksExit();
    statsExit();
    skillsExit();
    traitsExit();
    randomExit();
    badwordsExit();
    automapExit();
    paletteExit();
    wmWorldMap_exit();
    partyMembersExit();
    endgameDeathEndingExit();
    interfaceFontsExit();
    windowClose();
    messageListRepositoryExit();
    dbCloseAll();
    settingsExit(true);
    contentConfigExit();
    sfallConfigExit();
}

// 0x442D44
int gameHandleKey(int eventCode, bool isInCombatMode)
{
    // NOTE: Uninline.
    if (gameGetState() == GameState::DialogRequested) {
        _gdialogSystemEnter();
    }

    // CE: With smooth scrolling, poll held arrow keys every frame instead of
    // relying on key repeat, which waits 500 ms and then repeats slower than the
    // scroll speed. Held keys resolve like key events, so numpad arrows count
    // and Ctrl/Alt arrows are left to their own bindings. Skipped while the
    // keyboard is disabled (e.g. game_ui_disable), since key releases aren't
    // processed then; gameUiEnable resets the held keys afterwards.
    if (tileSmoothScrollIsEnabled() && gProgramIsActive && !keyboardIsDisabled()) {
        int dx = static_cast<int>(keyboardIsLogicalKeyHeld(KEY_ARROW_RIGHT)) - static_cast<int>(keyboardIsLogicalKeyHeld(KEY_ARROW_LEFT));
        int dy = static_cast<int>(keyboardIsLogicalKeyHeld(KEY_ARROW_DOWN)) - static_cast<int>(keyboardIsLogicalKeyHeld(KEY_ARROW_UP));
        if (dx != 0 || dy != 0) {
            // When a diagonal is blocked on one axis, keep moving along the
            // other. Compare the center tile rather than the return value:
            // an EDG boundary step returns -1 even though the view moved.
            int oldCenterTile = gCenterTile;
            if (mapScroll(dx, dy) == -1 && dx != 0 && dy != 0 && gCenterTile == oldCenterTile) {
                if (mapScroll(dx, 0) == -1 && gCenterTile == oldCenterTile) {
                    mapScroll(0, dy);
                }
            }
        }
    }

    if (eventCode == -1) {
        if ((mouseGetEvent() & MouseButtonEvent::Wheel) != MouseButtonEvent::None) {
            int wheelX;
            int wheelY;
            mouseGetWheel(&wheelX, &wheelY);

            int dx = 0;
            if (wheelX > 0) {
                dx = 1;
            } else if (wheelX < 0) {
                dx = -1;
            }

            int dy = 0;
            if (wheelY > 0) {
                dy = -1;
            } else if (wheelY < 0) {
                dy = 1;
            }

            mapScroll(dx, dy);
        }
        return 0;
    }

    if (eventCode == -2) {
        MouseButtonEvent mouseEvent = mouseGetEvent();
        int mouseX;
        int mouseY;
        mouseGetPosition(&mouseX, &mouseY);

        if ((mouseEvent & MouseButtonEvent::LeftButtonDown) != MouseButtonEvent::None) {
            if ((mouseEvent & MouseButtonEvent::LeftButtonRepeat) == MouseButtonEvent::None) {
                if (mouseX == _scr_size.left || mouseX == _scr_size.right
                    || mouseY == _scr_size.top || mouseY == _scr_size.bottom) {
                    _gmouse_clicked_on_edge = true;
                } else {
                    _gmouse_clicked_on_edge = false;
                }
            }
        } else {
            if ((mouseEvent & MouseButtonEvent::LeftButtonUp) != MouseButtonEvent::None) {
                _gmouse_clicked_on_edge = false;
            }
        }

        _gmouse_handle_event(mouseX, mouseY, mouseEvent);
        return 0;
    }

    if (_gmouse_is_scrolling()) {
        return 0;
    }

    switch (eventCode) {
    case -20:
        if (interfaceBarEnabled()) {
            _intface_use_item();
        }
        break;
    case -2:
        if (1) {
            MouseButtonEvent mouseEvent = mouseGetEvent();
            int mouseX;
            int mouseY;
            mouseGetPosition(&mouseX, &mouseY);

            if ((mouseEvent & MouseButtonEvent::LeftButtonDown) != MouseButtonEvent::None) {
                if ((mouseEvent & MouseButtonEvent::LeftButtonRepeat) == MouseButtonEvent::None) {
                    if (mouseX == _scr_size.left || mouseX == _scr_size.right
                        || mouseY == _scr_size.top || mouseY == _scr_size.bottom) {
                        _gmouse_clicked_on_edge = true;
                    } else {
                        _gmouse_clicked_on_edge = false;
                    }
                }
            } else {
                if ((mouseEvent & MouseButtonEvent::LeftButtonUp) != MouseButtonEvent::None) {
                    _gmouse_clicked_on_edge = false;
                }
            }

            _gmouse_handle_event(mouseX, mouseY, mouseEvent);
        }
        break;
    case KEY_CTRL_Q:
    case KEY_CTRL_X:
    case KEY_F10:
        soundPlayFile("ib1p1xx1");
        showQuitConfirmationDialog();
        break;
    case KEY_TAB:
        if (interfaceBarEnabled()
            && gPressedPhysicalKeys[SDL_SCANCODE_LALT] == 0
            && gPressedPhysicalKeys[SDL_SCANCODE_RALT] == 0) {
            soundPlayFile("ib1p1xx1");
            automapShow(true, false);
        }
        break;
    case KEY_CTRL_P:
        soundPlayFile("ib1p1xx1");
        showPause(false);
        break;
    case KEY_UPPERCASE_A:
    case KEY_LOWERCASE_A:
        if (interfaceBarEnabled()) {
            if (!isInCombatMode) {
                _combat(nullptr);
            }
        }
        break;
    case KEY_UPPERCASE_N:
    case KEY_LOWERCASE_N:
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            interfaceCycleItemAction();
        }
        break;
    case KEY_UPPERCASE_M:
    case KEY_LOWERCASE_M:
        gameMouseCycleMode();
        break;
    case KEY_UPPERCASE_B:
    case KEY_LOWERCASE_B:
        // change active hand
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            interfaceBarSwapHands(true);
        }
        break;
    case KEY_UPPERCASE_C:
    case KEY_LOWERCASE_C:
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            bool isoWasEnabled = isoDisable();
            characterEditorShow(false);
            if (isoWasEnabled) {
                isoEnable();
            }
        }
        break;
    case KEY_UPPERCASE_I:
    case KEY_LOWERCASE_I:
        // open inventory
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            inventoryOpen();
        }
        break;
    case KEY_ESCAPE:
    case KEY_UPPERCASE_O:
    case KEY_LOWERCASE_O:
        // options
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            showOptions();
        }
        break;
    case KEY_UPPERCASE_P:
    case KEY_LOWERCASE_P:
        // pipboy
        if (interfaceBarEnabled()) {
            if (isInCombatMode) {
                soundPlayFile("iisxxxx1");

                // Pipboy not available in combat!
                MessageListItem messageListItem;
                char title[128];
                stringCopy(title, getmsg(&gMiscMessageList, &messageListItem, 7));
                showDialogBox(title, nullptr, 0, 192, 116, COLOR_AMBER, nullptr, COLOR_AMBER, DialogBoxOptions::None);
            } else {
                soundPlayFile("ib1p1xx1");
                pipboyOpen(PipboyOpenIntent::Unspecified);
            }
        }
        break;
    case KEY_UPPERCASE_S:
    case KEY_LOWERCASE_S:
        // skilldex
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");

            // NOTE: There is an `inc` for this value to build jump table which
            // is not needed.
            SkilldexRC rc = skilldexOpen();

            gameHandleSkilldexResult(rc);
        }
        break;
    case KEY_UPPERCASE_Z:
    case KEY_LOWERCASE_Z:
        if (interfaceBarEnabled()) {
            if (isInCombatMode) {
                soundPlayFile("iisxxxx1");

                // Pipboy not available in combat!
                MessageListItem messageListItem;
                char title[128];
                stringCopy(title, getmsg(&gMiscMessageList, &messageListItem, 7));
                showDialogBox(title, nullptr, 0, 192, 116, COLOR_AMBER, nullptr, COLOR_AMBER, DialogBoxOptions::None);
            } else {
                soundPlayFile("ib1p1xx1");
                pipboyOpen(PipboyOpenIntent::Rest);
            }
        }
        break;
    case KEY_HOME:
        if (gDude->elevation != gElevation) {
            mapSetElevation(gDude->elevation);
        }

        if (gIsMapper) {
            tileSetCenter(gDude->tile, TILE_SET_CENTER_REFRESH_WINDOW);
        } else {
            _tile_scroll_to(gDude->tile, 2);
        }

        break;
    case KEY_1:
    case KEY_EXCLAMATION:
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            _action_skill_use(SKILL_SNEAK);
        }
        break;
    case KEY_2:
    case KEY_AT:
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            gameMouseSetCursor(MOUSE_CURSOR_USE_CROSSHAIR);
            gameMouseSetMode(GAME_MOUSE_MODE_USE_LOCKPICK);
        }
        break;
    case KEY_3:
    case KEY_NUMBER_SIGN:
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            gameMouseSetCursor(MOUSE_CURSOR_USE_CROSSHAIR);
            gameMouseSetMode(GAME_MOUSE_MODE_USE_STEAL);
        }
        break;
    case KEY_4:
    case KEY_DOLLAR:
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            gameMouseSetCursor(MOUSE_CURSOR_USE_CROSSHAIR);
            gameMouseSetMode(GAME_MOUSE_MODE_USE_TRAPS);
        }
        break;
    case KEY_5:
    case KEY_PERCENT:
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            gameMouseSetCursor(MOUSE_CURSOR_USE_CROSSHAIR);
            gameMouseSetMode(GAME_MOUSE_MODE_USE_FIRST_AID);
        }
        break;
    case KEY_6:
    case KEY_CARET:
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            gameMouseSetCursor(MOUSE_CURSOR_USE_CROSSHAIR);
            gameMouseSetMode(GAME_MOUSE_MODE_USE_DOCTOR);
        }
        break;
    case KEY_7:
    case KEY_AMPERSAND:
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            gameMouseSetCursor(MOUSE_CURSOR_USE_CROSSHAIR);
            gameMouseSetMode(GAME_MOUSE_MODE_USE_SCIENCE);
        }
        break;
    case KEY_8:
    case KEY_ASTERISK:
        if (interfaceBarEnabled()) {
            soundPlayFile("ib1p1xx1");
            gameMouseSetCursor(MOUSE_CURSOR_USE_CROSSHAIR);
            gameMouseSetMode(GAME_MOUSE_MODE_USE_REPAIR);
        }
        break;
    case KEY_MINUS:
    case KEY_UNDERSCORE:
        brightnessDecrease();
        break;
    case KEY_EQUAL:
    case KEY_PLUS:
        brightnessIncrease();
        break;
    case KEY_COMMA:
    case KEY_LESS:
        if (reg_anim_begin(ANIMATION_REQUEST_RESERVED) == 0) {
            animationRegisterRotateCounterClockwise(gDude);
            reg_anim_end();
        }
        break;
    case KEY_DOT:
    case KEY_GREATER:
        if (reg_anim_begin(ANIMATION_REQUEST_RESERVED) == 0) {
            animationRegisterRotateClockwise(gDude);
            reg_anim_end();
        }
        break;
    case KEY_SLASH:
    case KEY_QUESTION:
        if (1) {
            soundPlayFile("ib1p1xx1");

            int month;
            int day;
            int year;
            gameTimeGetDate(&month, &day, &year);

            MessageList messageList;
            if (messageListInit(&messageList)) {
                char path[COMPAT_MAX_PATH];
                snprintf(path, sizeof(path), "%s%s", gGameMsgPath, "editor.msg");

                if (messageListLoad(&messageList, path)) {
                    MessageListItem messageListItem;
                    messageListItem.num = 500 + month - 1;
                    if (messageListGetItem(&messageList, &messageListItem)) {
                        char* time = gameTimeGetTimeString();

                        char date[128];
                        snprintf(date, sizeof(date), "%s: %d/%d %s", messageListItem.text, day, year, time);

                        displayMonitorAddMessage(date);
                    }
                }

                messageListFree(&messageList);
            }
        }
        break;
    case KEY_F1:
        soundPlayFile("ib1p1xx1");
        showHelp();
        break;
    case KEY_F2:
        gameSoundSetMasterVolume(gameSoundGetMasterVolume() - 2047);
        break;
    case KEY_F3:
        gameSoundSetMasterVolume(gameSoundGetMasterVolume() + 2047);
        break;
    case KEY_CTRL_S:
    case KEY_F4:
        soundPlayFile("ib1p1xx1");
        if (lsgSaveGame(LoadSaveMode::Normal) == -1) {
            debugPrint("\n ** Error calling SaveGame()! **\n");
        }
        break;
    case KEY_CTRL_L:
    case KEY_F5:
        soundPlayFile("ib1p1xx1");
        if (lsgLoadGame(LoadSaveMode::Normal) == -1) {
            debugPrint("\n ** Error calling LoadGame()! **\n");
        }
        break;
    case KEY_F6:
        if (1) {
            soundPlayFile("ib1p1xx1");

            int rc = lsgSaveGame(LoadSaveMode::Quick);
            if (rc == -1) {
                debugPrint("\n ** Error calling SaveGame()! **\n");
            } else if (rc == 1) {
                MessageListItem messageListItem;
                // Quick save game successfully saved.
                char* msg = getmsg(&gMiscMessageList, &messageListItem, 5);
                displayMonitorAddMessage(msg);
            }
        }
        break;
    case KEY_F7:
        if (1) {
            soundPlayFile("ib1p1xx1");

            int rc = lsgLoadGame(LoadSaveMode::Quick);
            if (rc == -1) {
                debugPrint("\n ** Error calling LoadGame()! **\n");
            } else if (rc == 1) {
                MessageListItem messageListItem;
                // Quick load game successfully loaded.
                char* msg = getmsg(&gMiscMessageList, &messageListItem, 4);
                displayMonitorAddMessage(msg);
            }
        }
        break;
    case KEY_CTRL_V:
        if (1) {
            soundPlayFile("ib1p1xx1");

            char version[VERSION_MAX];
            versionGetVersion(version, sizeof(version));
            displayMonitorAddMessage(version);
            displayMonitorAddMessage(_aBuildHash);
            displayMonitorAddMessage(_aBuildDate);
        }
        break;
    case KEY_ARROW_LEFT:
    case KEY_ARROW_RIGHT:
    case KEY_ARROW_UP:
    case KEY_ARROW_DOWN:
        // Smooth scrolling polls held arrows above instead. A tap released
        // before the poll could see it still gets its step here.
        if (!tileSmoothScrollIsEnabled() || !keyboardIsLogicalKeyHeld(eventCode)) {
            mapScroll((eventCode == KEY_ARROW_RIGHT) - (eventCode == KEY_ARROW_LEFT),
                (eventCode == KEY_ARROW_DOWN) - (eventCode == KEY_ARROW_UP));
        }
        break;
    }

    return 0;
}

// game_ui_disable
// 0x443BFC
// pass allowScrolling = 1 to allow scrolling
void gameUiDisable(int allowScrolling)
{
    if (!gGameUiDisabled) {
        gameMouseObjectsHide();
        _gmouse_disable(allowScrolling);
        keyboardDisable();
        interfaceBarDisable();
        gGameUiDisabled = true;
    }
}

// game_ui_enable
// 0x443C30
void gameUiEnable()
{
    if (gGameUiDisabled) {
        interfaceBarEnable();
        keyboardEnable();
        keyboardReset();
        _gmouse_enable();
        gameMouseObjectsShow();
        gGameUiDisabled = false;
    }
}

// game_ui_is_disabled
// 0x443C60
bool gameUiIsDisabled()
{
    return gGameUiDisabled;
}

// 0x443C68
int gameGetGlobalVar(GameGlobalVar var)
{
    if (!globalVariableIsValid(var)) {
        debugPrint("ERROR: attempt to reference global var out of range: %d", var);
        return 0;
    }

    return gGameGlobalVars[var];
}

// 0x443C98
int gameSetGlobalVar(GameGlobalVar var, int value)
{
    if (!globalVariableIsValid(var)) {
        debugPrint("ERROR: attempt to reference global var out of range: %d", var);
        return -1;
    }

    // SFALL: Display karma changes.
    if (var == GVAR_PLAYER_REPUTATION) {
        bool shouldDisplayKarmaChanges = settings.ui.display_karma_changes;
        if (shouldDisplayKarmaChanges) {
            int diff = value - gGameGlobalVars[var];
            if (diff != 0) {
                char formattedMessage[80];
                if (diff > 0) {
                    snprintf(formattedMessage, sizeof(formattedMessage), "You gained %d karma.", diff);
                } else {
                    snprintf(formattedMessage, sizeof(formattedMessage), "You lost %d karma.", -diff);
                }
                displayMonitorAddMessage(formattedMessage);
            }
        }
    }

    gGameGlobalVars[var] = value;

    return 0;
}

// game_load_info
// 0x443CC8
int gameLoadGlobalVars()
{
    if (globalVarsRead("data\\vault13.gam", "GAME_GLOBAL_VARS:", &gGameGlobalVarsLength, &gGameGlobalVars) != 0) {
        return -1;
    }

    gGameGlobalPointers = reinterpret_cast<void**>(internal_malloc(sizeof(*gGameGlobalPointers) * gGameGlobalVarsLength));
    if (gGameGlobalPointers == nullptr) {
        return -1;
    }

    memset(gGameGlobalPointers, 0, sizeof(*gGameGlobalPointers) * gGameGlobalVarsLength);

    return 0;
}

// 0x443CE8
int globalVarsRead(const char* path, const char* section, int* variablesListLengthPtr, int** variablesListPtr)
{
    inventoryResetDude();

    File* stream = fileOpen(path, "rt");
    if (stream == nullptr) {
        return -1;
    }

    if (*variablesListLengthPtr != 0) {
        internal_free(*variablesListPtr);
        *variablesListPtr = nullptr;
        *variablesListLengthPtr = 0;
    }

    char string[260];
    if (section != nullptr) {
        while (fileReadString(string, 258, stream)) {
            if (strncmp(string, section, 16) == 0) {
                break;
            }
        }
    }

    while (fileReadString(string, 258, stream)) {
        if (string[0] == '\n') {
            continue;
        }

        if (string[0] == '/' && string[1] == '/') {
            continue;
        }

        char* semicolon = strchr(string, ';');
        if (semicolon != nullptr) {
            *semicolon = '\0';
        }

        *variablesListLengthPtr = *variablesListLengthPtr + 1;
        *variablesListPtr = (int*)internal_realloc(*variablesListPtr, sizeof(int) * *variablesListLengthPtr);

        if (*variablesListPtr == nullptr) {
            exit(1);
        }

        char* equals = strchr(string, '=');
        if (equals != nullptr) {
            sscanf(equals + 1, "%d", *variablesListPtr + *variablesListLengthPtr - 1);
        } else {
            (*variablesListPtr)[*variablesListLengthPtr - 1] = 0;
        }
    }

    fileClose(stream);

    return 0;
}

// 0x443E2C
GameState gameGetState()
{
    return gGameState;
}

// 0x443E34
int gameRequestState(GameState newGameState)
{
    switch (newGameState) {
    case GameState::Normal:
        newGameState = GameState::NormalPending;
        break;
    case GameState::DialogFinished:
        newGameState = GameState::DialogFinishedPending;
        break;
    case GameState::DialogActive:
        newGameState = GameState::DialogRequested;
        break;
    default:
        break;
    }

    if (gGameState == GameState::DialogActive && newGameState == GameState::DialogRequested) {
        return -1;
    }

    gGameState = newGameState;
    return 0;
}

// 0x443E90
void gameUpdateState()
{
    switch (gGameState) {
    case GameState::NormalPending:
        gGameState = GameState::Normal;
        break;
    case GameState::DialogFinishedPending:
        gGameState = GameState::DialogFinished;
        break;
    case GameState::DialogRequested:
        gGameState = GameState::DialogActive;
        break;
    default:
        break;
    }
}

// 0x443EF0
static int gameTakeScreenshot(int width, int height, unsigned char* buffer, unsigned char* palette)
{
    MessageListItem messageListItem;

    ScreenshotHandler* handler = screenshotHandlerDefaultImpl;

    const char* formatName = settings.system.screenshots_format.c_str();

    if (compat_stricmp(formatName, "png") == 0) {
        handler = screenshotHandlerPngImpl;
    }

    if (handler(width, height, buffer, palette) != 0) {
        // Error saving screenshot.
        messageListItem.num = 8;
        if (messageListGetItem(&gMiscMessageList, &messageListItem)) {
            displayMonitorAddMessage(messageListItem.text);
        }

        return -1;
    }

    // Saved screenshot.
    messageListItem.num = 3;
    if (messageListGetItem(&gMiscMessageList, &messageListItem)) {
        displayMonitorAddMessage(messageListItem.text);
    }

    return 0;
}

// NOTE: Inlined.
//
// 0x443F50
static void gameFreeGlobalVars()
{
    gGameGlobalVarsLength = 0;
    if (gGameGlobalVars != nullptr) {
        internal_free(gGameGlobalVars);
        gGameGlobalVars = nullptr;
    }

    if (gGameGlobalPointers != nullptr) {
        internal_free(gGameGlobalPointers);
        gGameGlobalPointers = nullptr;
    }
}

// 0x443F74
void showHelp()
{
    ScopedGameMode gm(GameMode::kHelp);

    bool isoWasEnabled = isoDisable();
    bool gameMouseWasVisible;
    if (isoWasEnabled) {
        gameMouseWasVisible = gameMouseObjectsIsVisible();
    } else {
        gameMouseWasVisible = false;
    }

    if (gameMouseWasVisible) {
        gameMouseObjectsHide();
    }

    gameMouseSetCursor(MOUSE_CURSOR_NONE);

    bool colorCycleWasEnabled = colorCycleEnabled();
    colorCycleDisable();

    // Cover other windows because Help uses its own palette. Modded Help art
    // can be larger than 640x480; keep its native size unless it needs to fit.
    int helpWidth = screenGetWidth();
    int helpHeight = screenGetHeight();
    int win = windowCreate(0, 0, helpWidth, helpHeight, COLOR_FIRST, WINDOW_HIDDEN | WINDOW_MOVE_ON_TOP);
    if (win != -1) {
        unsigned char* windowBuffer = windowGetBuffer(win);
        if (windowBuffer != nullptr) {
            FrmImage backgroundFrmImage;
            if (backgroundFrmImage.lock(InterfaceFrameId::HelpBackground)) {
                paletteSetEntries(gPaletteBlack);
                colorPaletteLoad("art\\intrface\\helpscrn.pal");
                blitBuffer2DCenteredAspectFit(backgroundFrmImage.getBuffer(),
                    Buffer2D(windowBuffer, helpWidth, helpHeight),
                    intensityColorTable[COLOR_BLACK][0],
                    false);

                windowShow(win);
                paletteSetEntries(_cmap);

                while (inputGetInput() == -1 && _game_user_wants_to_quit == GAME_QUIT_REQUEST_NONE) {
                    scheduler.finishUpdate();
                }

                while (mouseGetEvent() != MouseButtonEvent::None) {
                    inputGetInput();

                    scheduler.finishUpdate();
                }

                paletteSetEntries(gPaletteBlack);
            }
        }

        windowDestroy(win);
        colorPaletteLoad("color.pal");
        paletteSetEntries(_cmap);
    }

    if (colorCycleWasEnabled) {
        colorCycleEnable();
    }

    if (gameMouseWasVisible) {
        gameMouseObjectsShow();
    }

    if (isoWasEnabled) {
        isoEnable();
    }
}

// 0x4440B8
int showQuitConfirmationDialog()
{
    bool isoWasEnabled = isoDisable();

    bool gameMouseWasVisible;
    if (isoWasEnabled) {
        gameMouseWasVisible = gameMouseObjectsIsVisible();
    } else {
        gameMouseWasVisible = false;
    }

    if (gameMouseWasVisible) {
        gameMouseObjectsHide();
    }

    bool cursorWasHidden = cursorIsHidden();
    if (cursorWasHidden) {
        mouseShowCursor();
    }

    MouseCursorType oldCursor = gameMouseGetCursor();
    gameMouseSetCursor(MOUSE_CURSOR_ARROW);

    int rc;

    // Are you sure you want to quit?
    MessageListItem messageListItem;
    messageListItem.num = 0;
    if (messageListGetItem(&gMiscMessageList, &messageListItem)) {
        rc = showDialogBox(messageListItem.text, nullptr, 0, 169, 117, COLOR_AMBER, nullptr, COLOR_AMBER, DialogBoxOptions::YesNoButtons);
        if (rc != 0) {
            _game_user_wants_to_quit = GAME_QUIT_REQUEST_MAIN_MENU;
        }
    } else {
        rc = -1;
    }

    gameMouseSetCursor(oldCursor);

    if (cursorWasHidden) {
        mouseHideCursor();
    }

    if (gameMouseWasVisible) {
        gameMouseObjectsShow();
    }

    if (isoWasEnabled) {
        isoEnable();
    }

    return rc;
}

static void TryLoadBaseCEMod()
{
    bool found = false;
    bool openFailed = false;

    if (tryLoadBaseCEModAtPath(kBaseModPath, &found, &openFailed)) {
        return;
    }

#if __APPLE__ && TARGET_OS_OSX
    const char* bundleResourcesPath = getMacOsBundleResourcesPath();
    if (bundleResourcesPath != nullptr) {
        char absolutePath[COMPAT_MAX_PATH];
        snprintf(absolutePath, sizeof(absolutePath), "%s/ce.dat", bundleResourcesPath);
        if (tryLoadBaseCEModAtPath(absolutePath, &found, &openFailed)) {
            return;
        }
    }
#endif

    if (openFailed) {
        debugPrint("Error opening base mod file/folder!\n");
    } else {
        debugPrint("Error opening base mod: no file or folder name %s found.\n", kBaseModPath);
    }
}

static bool tryLoadBaseCEModAtPath(const char* path, bool* found, bool* openFailed)
{
    if (compat_access(path, 0) != 0) {
        return false;
    }

    if (found != nullptr) {
        *found = true;
    }

    debugPrint("Loading base FO:CE mod: %s\n", path);
    if (dbOpen(path) == -1) {
        if (openFailed != nullptr) {
            *openFailed = true;
        }
        return false;
    }

    return true;
}

// 0x44418C
static int gameDbInit()
{
    const char* master_dat_path = settings.system.master_dat_path.c_str();
    if (*master_dat_path == '\0') {
        master_dat_path = nullptr;
    }

    const char* master_patches_path = settings.system.master_patches_path.c_str();
    if (*master_patches_path == '\0') {
        master_patches_path = nullptr;
    }
    // Try to ensure that patches dir exists early. This is needed for auto-generated game.cfg later.
    if (master_patches_path != nullptr) {
        compat_mkdir_recursive(master_patches_path);
    }

    const char* critter_dat_path = settings.system.critter_dat_path.c_str();
    if (*critter_dat_path == '\0') {
        critter_dat_path = nullptr;
    }

    const char* critter_patches_path = settings.system.critter_patches_path.c_str();
    if (*critter_patches_path == '\0') {
        critter_patches_path = nullptr;
    }

    // Load archives in reverse priority order (dbOpen prepends to chain).
    // Resulting chain (head = highest priority):
    //   master_patches > critter_patches > mods > patchXXX.dat > ce.dat > f2_res_dat > critter.dat > master.dat

    if (dbOpen(master_dat_path) == -1) {
        showMessageBox("Could not find the master datafile. Please make sure the FALLOUT CD is in the drive and that you are running FALLOUT from the directory you installed it to.");
        return -1;
    }

    if (dbOpen(critter_dat_path) == -1) {
        showMessageBox("Could not find the critter datafile. Please make sure the FALLOUT CD is in the drive and that you are running FALLOUT from the directory you installed it to.");
        return -1;
    }

    const char* highResPatchDatPath = settings.system.f2_res_dat_path.c_str();
    if (*highResPatchDatPath != '\0' && compat_access(highResPatchDatPath, 0) == 0) {
        debugPrint("Loading HRP data mod: %s\n", highResPatchDatPath);
        dbOpen(highResPatchDatPath);
    }

    TryLoadBaseCEMod();

    char* path_file_name_template = nullptr;
    configGetString(&gSfallConfig, SFALL_CONFIG_MISC_KEY, SFALL_CONFIG_PATCH_FILE, &path_file_name_template);
    if (path_file_name_template == nullptr || *path_file_name_template == '\0') {
        path_file_name_template = (char*)"patch%03d.dat";
    }

    char filename[COMPAT_MAX_PATH];
    for (int patch_index = 0; patch_index < 1000; patch_index++) {
        snprintf(filename, sizeof(filename), path_file_name_template, patch_index);

        if (compat_access(filename, 0) != 0) {
            break;
        }
        dbOpen(filename);
    }

    sfallLoadMods();

    if (critter_patches_path != nullptr) {
        dbOpen(critter_patches_path);
    }

    if (master_patches_path != nullptr) {
        dbOpen(master_patches_path);
    }

    return 0;
}

// 0x444384
static void showSplash()
{
    int splash = settings.system.splash;

    char path[64];
    const char* language = settings.system.language.c_str();
    if (compat_stricmp(language, ENGLISH) != 0) {
        snprintf(path, sizeof(path), "art\\%s\\splash\\", language);
    } else {
        snprintf(path, sizeof(path), "art\\splash\\");
    }

    File* stream;
    for (int index = 0; index < SPLASH_COUNT; index++) {
        char filePath[64];
        snprintf(filePath, sizeof(filePath), "%ssplash%d.rix", path, splash);
        stream = fileOpen(filePath, "rb");
        if (stream != nullptr) {
            break;
        }

        splash++;

        if (splash >= SPLASH_COUNT) {
            splash = 0;
        }
    }

    if (stream == nullptr) {
        return;
    }

    unsigned char* palette = reinterpret_cast<unsigned char*>(internal_malloc(768));
    if (palette == nullptr) {
        fileClose(stream);
        return;
    }

    int version;
    fileReadInt32(stream, &version);
    if (version != 'RIX3') {
        fileClose(stream);
        return;
    }

    short width;
    fileRead(&width, sizeof(width), 1, stream);

    short height;
    fileRead(&height, sizeof(height), 1, stream);

    unsigned char* data = reinterpret_cast<unsigned char*>(internal_malloc(width * height));
    if (data == nullptr) {
        internal_free(palette);
        fileClose(stream);
        return;
    }

    paletteSetEntries(gPaletteBlack);
    fileSeek(stream, 10, SEEK_SET);
    fileRead(palette, 1, 768, stream);
    fileRead(data, 1, width * height, stream);
    fileClose(stream);

    // Use the darkest palette color for the border without changing the artwork.
    int darkestIndex = 0;
    int darkestBrightness = palette[0] + palette[1] + palette[2];
    for (int index = 1; index < 256; index++) {
        int brightness = palette[index * 3] + palette[index * 3 + 1] + palette[index * 3 + 2];
        if (brightness < darkestBrightness) {
            darkestIndex = index;
            darkestBrightness = brightness;
        }
    }

    screenClear(darkestIndex);

    int size = settings.ui.splash_screen_size;

    int screenWidth = screenGetWidth();
    int screenHeight = screenGetHeight();

    if (size != 0 || screenWidth < width || screenHeight < height) {
        int scaledWidth;
        int scaledHeight;

        if (size == 2) {
            scaledWidth = screenWidth;
            scaledHeight = screenHeight;
        } else {
            if (screenHeight * width >= screenWidth * height) {
                scaledWidth = screenWidth;
                scaledHeight = screenWidth * height / width;
            } else {
                scaledWidth = screenHeight * width / height;
                scaledHeight = screenHeight;
            }
        }

        unsigned char* scaled = reinterpret_cast<unsigned char*>(internal_malloc(static_cast<size_t>(scaledWidth) * scaledHeight));
        if (scaled != nullptr) {
            blitBufferToBufferStretch(data, width, height, width, scaled, scaledWidth, scaledHeight, scaledWidth);

            int x = screenWidth > scaledWidth ? (screenWidth - scaledWidth) / 2 : 0;
            int y = screenHeight > scaledHeight ? (screenHeight - scaledHeight) / 2 : 0;
            _scr_blit(scaled, scaledWidth, scaledHeight, 0, 0, scaledWidth, scaledHeight, x, y);
            paletteFadeTo(palette);

            internal_free(scaled);
        }
    } else {
        int x = (screenWidth - width) / 2;
        int y = (screenHeight - height) / 2;
        _scr_blit(data, width, height, 0, 0, width, height, x, y);
        paletteFadeTo(palette);
    }

    internal_free(data);
    internal_free(palette);

    settings.system.splash = splash + 1;
}

int gameShowDeathDialog(const char* message)
{
    bool isoWasEnabled = isoDisable();

    bool gameMouseWasVisible;
    if (isoWasEnabled) {
        gameMouseWasVisible = gameMouseObjectsIsVisible();
    } else {
        gameMouseWasVisible = false;
    }

    if (gameMouseWasVisible) {
        gameMouseObjectsHide();
    }

    bool cursorWasHidden = cursorIsHidden();
    if (cursorWasHidden) {
        mouseShowCursor();
    }

    MouseCursorType oldCursor = gameMouseGetCursor();
    gameMouseSetCursor(MOUSE_CURSOR_ARROW);

    GameQuitRequest oldUserWantsToQuit = _game_user_wants_to_quit;
    _game_user_wants_to_quit = GAME_QUIT_REQUEST_NONE;

    int rc = showDialogBox(message, nullptr, 0, 169, 117, COLOR_AMBER, nullptr, COLOR_AMBER, DialogBoxOptions::Large);

    _game_user_wants_to_quit = oldUserWantsToQuit;

    gameMouseSetCursor(oldCursor);

    if (cursorWasHidden) {
        mouseHideCursor();
    }

    if (gameMouseWasVisible) {
        gameMouseObjectsShow();
    }

    if (isoWasEnabled) {
        isoEnable();
    }

    return rc;
}

void* gameGetGlobalPointer(GameGlobalVar var)
{
    if (!globalVariableIsValid(var)) {
        debugPrint("ERROR: attempt to reference global pointer out of range: %d", var);
        return nullptr;
    }

    return gGameGlobalPointers[var];
}

int gameSetGlobalPointer(GameGlobalVar var, void* value)
{
    if (!globalVariableIsValid(var)) {
        debugPrint("ERROR: attempt to reference global var out of range: %d", var);
        return -1;
    }

    gGameGlobalPointers[var] = value;

    return 0;
}

GameMode::Flags GameMode::currentGameMode = kNone;

void GameMode::enterGameMode(GameMode::Flags gameMode)
{
    gameSpeedGetTicks();
    GameMode::Flags previousGameMode = currentGameMode;
    currentGameMode = currentGameMode | gameMode;
    gameSpeedGetTicks();
    if (currentGameMode != previousGameMode) {
        sfallOnGameModeChange(0, previousGameMode);
    }
}

void GameMode::exitGameMode(GameMode::Flags gameMode)
{
    gameSpeedGetTicks();
    GameMode::Flags previousGameMode = currentGameMode;
    currentGameMode = currentGameMode & ~gameMode;
    gameSpeedGetTicks();
    if (currentGameMode != previousGameMode) {
        sfallOnGameModeChange(0, previousGameMode);
    }
}

// remove game mode without triggering hooks
void GameMode::exitGameModeQuietly(GameMode::Flags gameMode)
{
    gameSpeedGetTicks();
    currentGameMode = currentGameMode & ~gameMode;
    gameSpeedGetTicks();
}

bool GameMode::isInGameMode(GameMode::Flags gameMode)
{
    return (currentGameMode & gameMode) != kNone;
}

ScopedGameMode::ScopedGameMode(GameMode::Flags gameMode)
{
    this->gameMode = gameMode;
    GameMode::enterGameMode(gameMode);
}

ScopedGameMode::~ScopedGameMode()
{
    GameMode::exitGameMode(gameMode);
}

void gameHandleSkilldexResult(SkilldexRC rc)
{
    GameMouseMode mode = GAME_MOUSE_MODE_INVALID;

    switch (rc) {
    case SKILLDEX_RC_ERROR:
        debugPrint("\n ** Error calling skilldex_select()! ** \n");
        break;
    case SKILLDEX_RC_SNEAK:
        _action_skill_use(SKILL_SNEAK);
        break;
    case SKILLDEX_RC_LOCKPICK:
        mode = GAME_MOUSE_MODE_USE_LOCKPICK;
        break;
    case SKILLDEX_RC_STEAL:
        mode = GAME_MOUSE_MODE_USE_STEAL;
        break;
    case SKILLDEX_RC_TRAPS:
        mode = GAME_MOUSE_MODE_USE_TRAPS;
        break;
    case SKILLDEX_RC_FIRST_AID:
        mode = GAME_MOUSE_MODE_USE_FIRST_AID;
        break;
    case SKILLDEX_RC_DOCTOR:
        mode = GAME_MOUSE_MODE_USE_DOCTOR;
        break;
    case SKILLDEX_RC_SCIENCE:
        mode = GAME_MOUSE_MODE_USE_SCIENCE;
        break;
    case SKILLDEX_RC_REPAIR:
        mode = GAME_MOUSE_MODE_USE_REPAIR;
        break;
    default:
        break;
    }

    if (mode != GAME_MOUSE_MODE_INVALID) {
        gameMouseSetCursor(MOUSE_CURSOR_USE_CROSSHAIR);
        gameMouseSetMode(mode);
    }
}

} // namespace fallout
