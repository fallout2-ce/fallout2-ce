#include "game_sound.h"

#include <stdio.h>
#include <string.h>

#include <vector>

#include "animation_defs.h"
#include "art.h"
#include "art_defs.h"
#include "audio.h"
#include "audio_channels.h"
#include "combat.h"
#include "content_config.h"
#include "debug.h"
#include "game_config.h"
#include "input.h"
#include "item.h"
#include "map.h"
#include "memory.h"
#include "movie.h"
#include "object.h"
#include "platform_compat.h"
#include "pointer_registry.h"
#include "proto.h"
#include "queue.h"
#include "random.h"
#include "script_sound.h"
#include "settings.h"
#include "sound_effects_cache.h"
#include "stat.h"
#include "svga.h"
#include "window_manager.h"
#include "worldmap.h"
#include "xfile.h"

namespace fallout {

// 0x5035BC aSoundSfx
static char _aSoundSfx[] = "sound\\sfx\\";

// Voiced Pip-Boy lines (holodisk narration) live in their own folder, apart
// from NPC speech.
static const char* _sound_pipboy_path = "sound\\pipboy\\";

// 0x5035C8 aSoundMusic_0
static char _aSoundMusic_0[] = "sound\\music\\";

// 0x5035D8 aSoundSpeech_0
static char _aSoundSpeech_0[] = "sound\\speech\\";

// 0x518E30 gsound_initialized
static bool gGameSoundInitialized = false;

// 0x518E34 gsound_debug
static bool gGameSoundDebugEnabled = false;

// 0x518E38 gsound_background_enabled
static bool gMusicEnabled = false;

// 0x518E3C gsound_background_df_vol
static int _gsound_background_df_vol = 0;

// 0x518E40 gsound_background_fade
static int _gsound_background_fade = 0;

// 0x518E44 gsound_speech_enabled
static bool gSpeechEnabled = false;

// 0x518E48 gsound_sfx_enabled
static bool gSoundEffectsEnabled = false;

// number of active effects (max is the SFX channel count)
static int _gsound_active_effect_counter;

// 0x518E50
// background music
static Sound* gBackgroundSound = nullptr;

// 0x518E54 gsound_speech_tag
static Sound* gSpeechSound = nullptr;

// 0x518E58 gsound_background_callback_fp
static SoundEndCallback* gBackgroundSoundEndCallback = nullptr;

// 0x518E5C gsound_speech_callback_fp
static SoundEndCallback* gSpeechEndCallback = nullptr;

// 0x518E60 snd_lookup_weapon_type
static constexpr char _snd_lookup_weapon_type[] = {
    'R', // WeaponSoundEffect::Ready
    'A', // WeaponSoundEffect::Attack
    'O', // WeaponSoundEffect::Out of ammo
    'F', // WeaponSoundEffect::Firing
    'H', // WeaponSoundEffect::Hit
};

// 0x518E65 snd_lookup_scenery_action
static constexpr char _snd_lookup_scenery_action[] = {
    'O', // ScenerySoundEffect::Open
    'C', // ScenerySoundEffect::Close
    'L', // ScenerySoundEffect::Lock
    'N', // ScenerySoundEffect::Unlock
    'U', // ScenerySoundEffect::Use
};

// 0x518E6C background_storage_requested
static GameSoundStorageType _background_storage_requested = GameSoundStorageType::Invalid;

// 0x518E70 background_loop_requested
static GameSoundLoopingMode _background_loop_requested = GameSoundLoopingMode::Invalid;

// 0x518E74 sound_sfx_path
static char* _sound_sfx_path = _aSoundSfx;

// 0x518E78 sound_music_path1
static char* _sound_music_path1 = nullptr;

// 0x518E7C sound_music_path2
static char* _sound_music_path2 = nullptr;

// 0x518E80 sound_speech_path
static char* _sound_speech_path = _aSoundSpeech_0;

// 0x518E84 master_volume
static int gMasterVolume = VOLUME_MAX;

// 0x518E88 background_volume
int gMusicVolume = VOLUME_MAX;

// 0x518E8C speech_volume
static int gSpeechVolume = VOLUME_MAX;

// 0x518E90 sndfx_volume
static int gSoundEffectsVolume = VOLUME_MAX;

// One channel of a [GameSoundChannelPool]. [serial] orders sounds by start
// time, so the oldest one can be evicted when the pool is full.
struct GameSoundChannelSlot {
    Sound* sound = nullptr;
    unsigned int serial = 0;
    // Object speaking the line, or nullptr. Only compared, never
    // dereferenced, so it is safe if the object is gone.
    Object* speaker = nullptr;
};

// Fixed-size pool of channels for one [AudioChannelType]. Slots are sized
// once in [gameSoundInit] so their addresses stay valid as callback data.
struct GameSoundChannelPool {
    std::vector<GameSoundChannelSlot> slots;
    unsigned int nextSerial = 0;
};

static GameSoundChannelPool floatChannelPool;
static GameSoundChannelPool pipboyChannelPool;

// 0x518E94 detectDevices
static int _detectDevices = -1;

// 0x518E98 lastTime_1
static int _lastTime_1 = 0;

// 0x596FB5 sfx_file_name
static char _sfx_file_name[13];

// NOTE: I'm mot sure about it's size. Why not MAX_PATH?
//
// 0x596FC2 background_fname_requested
static char gBackgroundSoundFileName[270];

static void soundEffectsEnable();
static void soundEffectsDisable();
static int soundEffectsIsEnabled();
static void backgroundSoundDisable();
static void backgroundSoundEnable();
static int backgroundSoundGetDuration();
static void speechDisable();
static void speechEnable();
static int _gsound_speech_volume_get_set(int volume);
static void speechPause();
static void speechResume();
static void _gsound_bkg_proc();
static int gameSoundFileOpen(const char* fname, AudioFileInfo* info, bool* isMemoryBackedPtr);
static long _gsound_write_();
static long gameSoundFileTellNotImplemented(int handle);
static int gameSoundFileWrite(int handle, const void* buf, unsigned int size);
static int gameSoundFileClose(int handle);
static int gameSoundFileRead(int handle, void* buf, unsigned int size);
static long gameSoundFileSeek(int handle, long offset, int origin);
static long gameSoundFileTell(int handle);
static long gameSoundFileGetSize(int handle);
static bool gameSoundIsCompressed(char* filePath);
static void speechCallback(void* userData, SoundCallbackEvent event);
static void backgroundSoundCallback(void* userData, SoundCallbackEvent event);
static void soundEffectCallback(void* userData, SoundCallbackEvent event);
static int _gsound_background_allocate(Sound** outSound, GameSoundStorageType storageType, GameSoundLoopingMode loopingMode);
static int gameSoundFindBackgroundSoundPath(char* dest, const char* src);
static int gameSoundFindSpeechSoundPath(char* dest, const char* src);
static int gameSoundFindAcmFile(char* dest, const char* directory, const char* name);
static int backgroundSoundPlay();
static int speechPlay();
static int _gsound_get_music_path(char** out_value, const char* key);
static Sound* _gsound_get_sound_ready_for_effect();
static int _gsound_setup_paths();
static void gameSoundChannelPoolInit(GameSoundChannelPool* pool, AudioChannelType type);
static void gameSoundChannelPoolStopAll(GameSoundChannelPool* pool);
static void gameSoundChannelPoolSetVolume(GameSoundChannelPool* pool, int volume);
static int gameSoundChannelPoolPlay(GameSoundChannelPool* pool, const char* path, int volume, Object* speaker);
static void gameSoundChannelPoolSetSpeaker(GameSoundChannelPool* pool, unsigned int serial, Object* speaker);
static void gameSoundChannelSlotCallback(void* userData, SoundCallbackEvent event);

// Generic decoded backend: supports arbitrary script/speech paths via audio decoders.
const SoundFileIO gGameSoundAudioIO = {
    audioOpen,
    audioClose,
    audioRead,
    audioWrite,
    audioSeek,
    audioTell,
    audioGetSize,
    -1,
};

// 0x44FC70
int gameSoundInit()
{
    if (gGameSoundInitialized) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Trying to initialize gsound twice.\n");
        }
        return -1;
    }

    if (!settings.sound.initialize) {
        return 0;
    }

    gGameSoundDebugEnabled = settings.sound.debug;

    if (gGameSoundDebugEnabled) {
        debugPrint("Initializing sound system...");
    }

    if (_gsound_get_music_path(&_sound_music_path1, GAME_CONFIG_MUSIC_PATH1_KEY) != 0) {
        return -1;
    }

    if (_gsound_get_music_path(&_sound_music_path2, GAME_CONFIG_MUSIC_PATH2_KEY) != 0) {
        return -1;
    }

    if (strlen(_sound_music_path1) > 247 || strlen(_sound_music_path2) > 247) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Music paths way too long.\n");
        }
        return -1;
    }

    // gsound_setup_paths
    if (_gsound_setup_paths() != 0) {
        return -1;
    }

    soundSetMemoryProcs(internal_malloc, internal_realloc, internal_free);

    // initialize direct sound
    if (soundInit(_detectDevices, 24, 0x8000, 0x8000, 22050, audioChannelsGetTotal()) != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed!\n");
        }

        return -1;
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("success.\n");
    }

    gameSoundChannelPoolInit(&floatChannelPool, AUDIO_CHANNEL_FLOAT);
    gameSoundChannelPoolInit(&pipboyChannelPool, AUDIO_CHANNEL_PIPBOY);
    scriptSoundInit();

    audioInit(gameSoundIsCompressed);

    int cacheSize = settings.sound.cache_size;
    if (cacheSize >= 0x40000) {
        debugPrint("\n!!! Config file needs adustment.  Please remove the ");
        debugPrint("cache_size line and run fallout again.  This will reset ");
        debugPrint("cache_size to the new default, which is expressed in K.\n");
        return -1;
    }

    if (soundEffectsCacheInit(cacheSize << 10, _sound_sfx_path) != 0) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Unable to initialize sound effects cache.\n");
        }
    }

    if (soundSetDefaultFileIO(gameSoundFileOpen, gameSoundFileClose, gameSoundFileRead, gameSoundFileWrite, gameSoundFileSeek, gameSoundFileTell, gameSoundFileGetSize) != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Failure setting sound I/O calls.\n");
        }
        return -1;
    }

    tickersAdd(_gsound_bkg_proc);
    gGameSoundInitialized = true;

    // SOUNDS
    if (gGameSoundDebugEnabled) {
        debugPrint("Sounds are ");
    }

    if (settings.sound.sounds) {
        // NOTE: Uninline.
        soundEffectsEnable();
    } else {
        if (gGameSoundDebugEnabled) {
            debugPrint(" not ");
        }
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("on.\n");
    }

    // MUSIC
    if (gGameSoundDebugEnabled) {
        debugPrint("Music is ");
    }

    if (settings.sound.music) {
        // NOTE: Uninline.
        backgroundSoundEnable();
    } else {
        if (gGameSoundDebugEnabled) {
            debugPrint(" not ");
        }
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("on.\n");
    }

    // SPEEECH
    if (gGameSoundDebugEnabled) {
        debugPrint("Speech is ");
    }

    if (settings.sound.speech) {
        // NOTE: Uninline.
        speechEnable();
    } else {
        if (gGameSoundDebugEnabled) {
            debugPrint(" not ");
        }
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("on.\n");
    }

    gMasterVolume = settings.sound.master_volume;
    gameSoundSetMasterVolume(gMasterVolume);

    gMusicVolume = settings.sound.music_volume;
    backgroundSoundSetVolume(gMusicVolume);

    gSoundEffectsVolume = settings.sound.sndfx_volume;
    soundEffectsSetVolume(gSoundEffectsVolume);

    gSpeechVolume = settings.sound.speech_volume;
    speechSetVolume(gSpeechVolume);

    _gsound_background_fade = 0;
    gBackgroundSoundFileName[0] = '\0';

    return 0;
}

// 0x450164
void gameSoundReset()
{
    if (!gGameSoundInitialized) {
        return;
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("Resetting sound system...");
    }

    // NOTE: Uninline.
    speechDelete();

    floatSoundStopAll();
    pipboySoundStop();

    if (_gsound_background_df_vol) {
        // NOTE: Uninline.
        backgroundSoundEnable();
    }

    backgroundSoundDelete();

    _gsound_background_fade = 0;

    scriptSoundExit();

    soundDeleteAll();

    soundEffectsCacheFlush();

    _gsound_active_effect_counter = 0;

    if (gGameSoundDebugEnabled) {
        debugPrint("done.\n");
    }

    return;
}

// 0x450244
int gameSoundExit()
{
    if (!gGameSoundInitialized) {
        return -1;
    }

    tickersRemove(_gsound_bkg_proc);

    // NOTE: Uninline.
    speechDelete();

    floatSoundStopAll();
    pipboySoundStop();

    backgroundSoundDelete();
    soundExit();
    soundEffectsCacheExit();
    audioExit();

    internal_free(_sound_music_path1);
    internal_free(_sound_music_path2);

    gGameSoundInitialized = false;

    return 0;
}

// NOTE: Inlined.
//
// 0x4502BC
void soundEffectsEnable()
{
    if (gGameSoundInitialized) {
        gSoundEffectsEnabled = true;
    }
}

// NOTE: Inlined.
//
// 0x4502D0
void soundEffectsDisable()
{
    if (gGameSoundInitialized) {
        gSoundEffectsEnabled = false;
    }
}

// 0x4502E4
int soundEffectsIsEnabled()
{
    return gSoundEffectsEnabled;
}

// 0x4502EC
int gameSoundSetMasterVolume(int volume)
{
    if (!gGameSoundInitialized) {
        return -1;
    }

    if (volume < VOLUME_MIN || volume > VOLUME_MAX) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Requested master volume out of range.\n");
        }
        return -1;
    }

    if (_gsound_background_df_vol && volume != 0 && backgroundSoundGetVolume() != 0) {
        // NOTE: Uninline.
        backgroundSoundEnable();
        _gsound_background_df_vol = 0;
    }

    if (_soundSetMasterVolume(volume) != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Error setting master sound volume.\n");
        }
        return -1;
    }

    gMasterVolume = volume;
    if (gMusicEnabled && volume == 0) {
        // NOTE: Uninline.
        backgroundSoundDisable();
        _gsound_background_df_vol = 1;
    }

    return 0;
}

// 0x450410
int gameSoundGetMasterVolume()
{
    return gMasterVolume;
}

// 0x450418
int soundEffectsSetVolume(int volume)
{
    if (!gGameSoundInitialized || volume < VOLUME_MIN || volume > VOLUME_MAX) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Error setting sfx volume.\n");
        }
        return -1;
    }

    gSoundEffectsVolume = volume;

    return 0;
}

// 0x450454
int soundEffectsGetVolume()
{
    return gSoundEffectsVolume;
}

// NOTE: Inlined.
//
// 0x45045C
void backgroundSoundDisable()
{
    if (gGameSoundInitialized) {
        if (gMusicEnabled) {
            backgroundSoundDelete();
            movieSetVolume(0);
            gMusicEnabled = false;
        }
    }
}

// NOTE: Inlined.
//
// 0x450488
void backgroundSoundEnable()
{
    if (gGameSoundInitialized) {
        if (!gMusicEnabled) {
            movieSetVolume((int)(gMusicVolume * 0.94));
            gMusicEnabled = true;
            backgroundSoundRestart(GameSoundReadLimitMode::LimitAfter);
        }
    }
}

// 0x4504D4
int backgroundSoundIsEnabled()
{
    return gMusicEnabled;
}

// 0x4504DC
void backgroundSoundSetVolume(int volume)
{
    if (!gGameSoundInitialized) {
        return;
    }

    if (volume < VOLUME_MIN || volume > VOLUME_MAX) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Requested background volume out of range.\n");
        }
        return;
    }

    gMusicVolume = volume;

    if (_gsound_background_df_vol) {
        // NOTE: Uninline.
        backgroundSoundEnable();
        _gsound_background_df_vol = 0;
    }

    if (gMusicEnabled) {
        movieSetVolume((int)(volume * 0.94));
    }

    if (gMusicEnabled) {
        if (gBackgroundSound != nullptr) {
            soundSetVolume(gBackgroundSound, (int)(gMusicVolume * 0.94));
        }
    }

    if (gMusicEnabled) {
        if (volume == 0 || gameSoundGetMasterVolume() == 0) {
            // NOTE: Uninline.
            backgroundSoundDisable();
            _gsound_background_df_vol = 1;
        }
    }
}

// 0x450618
int backgroundSoundGetVolume()
{
    return gMusicVolume;
}

//
int _gsound_background_volume_get_set(int volume)
{
    int oldMusicVolume = gMusicVolume;
    backgroundSoundSetVolume(volume);
    return oldMusicVolume;
}

// 0x450650
void backgroundSoundSetEndCallback(SoundEndCallback* callback)
{
    gBackgroundSoundEndCallback = callback;
}

// NOTE: There are no references to this function.
//
// 0x450670
int backgroundSoundGetDuration()
{
    int duration = 0;
    SoundError rc = soundGetDuration(gBackgroundSound, &duration);
    if (rc != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("soundGetDuration returned: %d, %s\n", rc, soundGetErrorDescription(rc));
        }

        return 0;
    }

    return duration;
}

/*
    [fileName] is base file name, without path and extension.

    readLimitMode
        GameSoundReadLimitMode::LoadNoPlay = don't auto play sound after loading
        GameSoundReadLimitMode::LimitBefore = set read limit before soundLoad, autoplay
        GameSoundReadLimitMode::LimitAfter = set read limit after soundLoad, autoplay
    storageType
        GameSoundStorageType::Memory = load entire sound into memory before playing
        GameSoundStorageType::Stream = stream sound from disk while playing
    loopingMode
        GameSoundLoopingMode::NoLoop
        GameSoundLoopingMode::Loop

    examples:
        backgroundSoundLoad("akiss", GameSoundReadLimitMode::LimitAfter, GameSoundStorageType::Stream, GameSoundLoopingMode::NoLoop) (endgame)
        backgroundSoundLoad("10labone", GameSoundReadLimitMode::LimitBefore, GameSoundStorageType::Stream, GameSoundLoopingMode::Loop); (endgame)
        backgroundSoundLoad(fileName, readLimitMode, GameSoundStorageType::Stream, GameSoundLoopingMode::Loop); (map music)
        backgroundSoundLoad("wind2", GameSoundReadLimitMode::LimitAfter, GameSoundStorageType::Memory, GameSoundLoopingMode::Loop); (map load sound)

        these use the last storage/loop settings passed to backgroundSoundLoad
        backgroundSoundRestart(GameSoundReadLimitMode::LimitBefore); (end of of script)
        backgroundSoundRestart(GameSoundReadLimitMode::LimitAfter); (game init, volume change)

    0x45067C
*/
int backgroundSoundLoad(const char* fileName, GameSoundReadLimitMode readLimitMode, GameSoundStorageType storageType, GameSoundLoopingMode loopingMode)
{
    if (fileName == nullptr || strlen(fileName) >= sizeof(gBackgroundSoundFileName)) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Background sound file name is too long.\n");
        }
        return -1;
    }

    _background_storage_requested = storageType;
    _background_loop_requested = loopingMode;

    if (gBackgroundSoundFileName != fileName) {
        strcpy(gBackgroundSoundFileName, fileName);
    }

    if (!gGameSoundInitialized) {
        return -1;
    }

    if (!gMusicEnabled) {
        return -1;
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("Loading background sound file %s...", fileName);
    }

    backgroundSoundDelete();

    char path[COMPAT_MAX_PATH + 1];
    int rc = gameSoundFindBackgroundSoundPath(path, fileName);

    if (rc != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("'failed because the file could not be found.\n");
        }

        return -1;
    }

    GameSoundLoadOptions loadOptions = {
        readLimitMode,
        storageType,
        loopingMode,
        3,
        backgroundSoundCallback,
        nullptr,
    };

    rc = gameSoundLoadSound(&gBackgroundSound, path, &gGameSoundAudioIO, &loadOptions);
    if (rc != 0) {
        gBackgroundSound = nullptr;
        return -1;
    }

    if (readLimitMode == GameSoundReadLimitMode::LoadNoPlay) {
        return 0;
    }

    rc = backgroundSoundPlay();
    if (rc != 0) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed starting to play.\n");
        }

        soundDelete(gBackgroundSound);
        gBackgroundSound = nullptr;

        return -1;
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("succeeded.\n");
    }

    return 0;
}

// 0x450A08
int _gsound_background_play_level_music(const char* fileName, GameSoundReadLimitMode readLimitMode)
{
    int gaplessMusic = settings.sound.gapless_music;
    if (fileName == nullptr) {
        return -1;
    }

    bool isPlaying = backgoundSoundIsPlaying();

    if (isPlaying && gaplessMusic) {
        if (compat_stricmp(fileName, gBackgroundSoundFileName) == 0) {
            return 0;
        }
    }

    return backgroundSoundLoad(fileName, readLimitMode, GameSoundStorageType::Stream, GameSoundLoopingMode::Loop);
}

const char* gameSoundGetMusicOverride(const char* key, const char* defaultValue)
{
    char* value = nullptr;
    configGetString(&gContentConfig, CONTENT_CONFIG_SOUND_SECTION, key, &value, nullptr);
    return value != nullptr && value[0] != '\0' ? value : defaultValue;
}

// 0x450AB4
void backgroundSoundDelete()
{
    if (gGameSoundInitialized && gMusicEnabled && gBackgroundSound) {
        if (_gsound_background_fade) {
            if (_soundFade(gBackgroundSound, 2000, 0) == SOUND_NO_ERROR) {
                gBackgroundSound = nullptr;
                return;
            }
        }

        soundDelete(gBackgroundSound);
        gBackgroundSound = nullptr;
    }
}

// 0x450B0C
void backgroundSoundRestart(GameSoundReadLimitMode readLimitMode)
{
    if (gBackgroundSoundFileName[0] != '\0') {
        if (backgroundSoundLoad(gBackgroundSoundFileName, readLimitMode, _background_storage_requested, _background_loop_requested) != 0) {
            if (gGameSoundDebugEnabled)
                debugPrint(" background restart failed ");
        }
    }
}

// 0x450B50
void backgroundSoundPause()
{
    if (gBackgroundSound != nullptr) {
        soundPause(gBackgroundSound);
    }
}

// 0x450B64
void backgroundSoundResume()
{
    if (gBackgroundSound != nullptr) {
        soundResume(gBackgroundSound);
    }
}

// TODO: could be made more precise by querying the sound, checking volume, &c.
bool backgoundSoundIsPlaying()
{
    return gBackgroundSound != nullptr;
}

int gameSoundLoadSound(Sound** soundPtr, const char* path, const SoundFileIO* fileIO, const GameSoundLoadOptions* options)
{
    if (soundPtr == nullptr || path == nullptr || fileIO == nullptr || options == nullptr) {
        return -1;
    }

    Sound* sound = nullptr;
    if (_gsound_background_allocate(&sound, options->storageType, options->loopingMode) != 0) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed because sound could not be allocated.\n");
        }
        return -1;
    }

    if (soundSetFileIO(sound,
            fileIO->open,
            fileIO->close,
            fileIO->read,
            fileIO->write,
            fileIO->seek,
            fileIO->tell,
            fileIO->filelength)
        != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed because file IO could not be set.\n");
        }
        soundDelete(sound);
        return -1;
    }

    if (options->channels != 0 && soundSetChannels(sound, options->channels) != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed because the channel could not be set.\n");
        }
        soundDelete(sound);
        return -1;
    }

    if (options->loopingMode == GameSoundLoopingMode::Loop && soundSetLooping(sound, 0xFFFF) != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed because looping could not be set.\n");
        }
        soundDelete(sound);
        return -1;
    }

    if (options->callback != nullptr && soundSetCallback(sound, options->callback, options->callbackUserData) != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("soundSetCallback failed.\n");
        }
    }

    if (options->readLimitMode == GameSoundReadLimitMode::LimitBefore && soundSetReadLimit(sound, 0x40000) != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("unable to set read limit ");
        }
    }

    char pathCopy[COMPAT_MAX_PATH + 1];
    snprintf(pathCopy, sizeof(pathCopy), "%s", path);
    if (soundLoad(sound, pathCopy) != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed on call to soundLoad.\n");
        }
        soundDelete(sound);
        return -1;
    }

    if (options->readLimitMode != GameSoundReadLimitMode::LimitBefore && soundSetReadLimit(sound, 0x40000) != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("unable to set read limit ");
        }
    }

    *soundPtr = sound;
    return 0;
}

// NOTE: Inlined.
//
// 0x450B78
void speechDisable()
{
    if (gGameSoundInitialized) {
        if (gSpeechEnabled) {
            speechDelete();
            gSpeechEnabled = false;
        }
    }
}

// NOTE: Inlined.
//
// 0x450BC0
void speechEnable()
{
    if (gGameSoundInitialized) {
        if (!gSpeechEnabled) {
            gSpeechEnabled = true;
        }
    }
}

// 0x450BE0
int speechIsEnabled()
{
    return gSpeechEnabled;
}

// 0x450BE8
void speechSetVolume(int volume)
{
    if (!gGameSoundInitialized) {
        return;
    }

    if (volume < VOLUME_MIN || volume > VOLUME_MAX) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Requested speech volume out of range.\n");
        }
        return;
    }

    gSpeechVolume = volume;

    if (gSpeechEnabled) {
        if (gSpeechSound != nullptr) {
            soundSetVolume(gSpeechSound, (int)(volume * 0.69));
        }
    }

    // Voiced floats and Pip-Boy lines follow the speech slider until they
    // get sliders of their own.
    gameSoundChannelPoolSetVolume(&floatChannelPool, (int)(volume * 0.69));
    gameSoundChannelPoolSetVolume(&pipboyChannelPool, (int)(volume * 0.69));
}

// 0x450C5C
int speechGetVolume()
{
    return gSpeechVolume;
}

// 0x450C64
int _gsound_speech_volume_get_set(int volume)
{
    int oldVolume = gSpeechVolume;
    speechSetVolume(volume);
    return oldVolume;
}

// 0x450C74
void speechSetEndCallback(SoundEndCallback* callback)
{
    gSpeechEndCallback = callback;
}

// 0x450C94
int speechGetDuration()
{
    int duration = 0;
    SoundError rc = soundGetDuration(gSpeechSound, &duration);
    if (rc != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("soundGetDuration returned: %d, %s\n", rc, soundGetErrorDescription(rc));
        }

        return 0;
    }

    return duration;
}

// 0x450CA0
int speechLoad(const char* fileName, GameSoundReadLimitMode readLimitMode, GameSoundStorageType storageType, GameSoundLoopingMode loopingMode)
{
    char path[COMPAT_MAX_PATH + 1];

    if (!gGameSoundInitialized) {
        return -1;
    }

    if (!gSpeechEnabled) {
        return -1;
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("Loading speech sound file %s%s...", fileName, ".ACM");
    }

    // uninline
    speechDelete();

    if (gameSoundFindSpeechSoundPath(path, fileName)) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed because the file could not be found.\n");
        }
        return -1;
    }

    GameSoundLoadOptions loadOptions = {
        readLimitMode,
        storageType,
        loopingMode,
        0,
        speechCallback,
        nullptr,
    };

    if (gameSoundLoadSound(&gSpeechSound, path, &gGameSoundAudioIO, &loadOptions) != 0) {
        gSpeechSound = nullptr;
        return -1;
    }

    if (readLimitMode == GameSoundReadLimitMode::LoadNoPlay) {
        return 0;
    }

    if (speechPlay()) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed starting to play.\n");
        }
        soundDelete(gSpeechSound);
        gSpeechSound = nullptr;
        return -1;
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("succeeded.\n");
    }

    return 0;
}

// 0x450F8C
int _gsound_speech_play_preloaded()
{
    if (!gGameSoundInitialized) {
        return -1;
    }

    if (!gSpeechEnabled) {
        return -1;
    }

    if (gSpeechSound == nullptr) {
        return -1;
    }

    if (soundIsPlaying(gSpeechSound)) {
        return -1;
    }

    if (soundIsPaused(gSpeechSound)) {
        return -1;
    }

    if (_soundDone(gSpeechSound)) {
        return -1;
    }

    if (speechPlay() != 0) {
        soundDelete(gSpeechSound);
        gSpeechSound = nullptr;

        return -1;
    }

    return 0;
}

// 0x451024
void speechDelete()
{
    if (gGameSoundInitialized && gSpeechEnabled) {
        if (gSpeechSound != nullptr) {
            soundDelete(gSpeechSound);
            gSpeechSound = nullptr;
        }
    }
}

// 0x451054
void speechPause()
{
    if (gSpeechSound != nullptr) {
        soundPause(gSpeechSound);
    }
}

// 0x451068
void speechResume()
{
    if (gSpeechSound != nullptr) {
        soundResume(gSpeechSound);
    }
}

int floatSoundPlay(const char* fileName, Object* speaker)
{
    if (!gGameSoundInitialized || !gSpeechEnabled || !settings.sound.float_speech) {
        return -1;
    }

    if (fileName == nullptr || fileName[0] == '\0' || gSpeechVolume == 0) {
        return -1;
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("Loading float sound file %s%s...", fileName, ".ACM");
    }

    char path[COMPAT_MAX_PATH + 1];
    if (gameSoundFindSpeechSoundPath(path, fileName) != 0) {
        // sfall plays voiced combat taunts from sound\sfx\, so look there
        // too for mods made for it.
        if (gameSoundFindAcmFile(path, _sound_sfx_path, fileName) != 0) {
            if (gGameSoundDebugEnabled) {
                debugPrint("failed because the file could not be found.\n");
            }
            return -1;
        }
    }

    // Same scaling as speech, so they sound equally loud.
    return gameSoundChannelPoolPlay(&floatChannelPool, path, (int)(gSpeechVolume * 0.69), speaker);
}

void floatSoundStopAll()
{
    gameSoundChannelPoolStopAll(&floatChannelPool);
}

unsigned int floatSoundNextSerial()
{
    return floatChannelPool.nextSerial;
}

void floatSoundSetSpeaker(unsigned int serial, Object* speaker)
{
    gameSoundChannelPoolSetSpeaker(&floatChannelPool, serial, speaker);
}

int pipboySoundPlay(const char* fileName)
{
    if (!gGameSoundInitialized || !gSpeechEnabled || !settings.sound.pipboy_speech) {
        return -1;
    }

    if (fileName == nullptr || fileName[0] == '\0' || gSpeechVolume == 0) {
        return -1;
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("Loading Pip-Boy sound file %s%s...", fileName, ".ACM");
    }

    char path[COMPAT_MAX_PATH + 1];
    if (gameSoundFindAcmFile(path, _sound_pipboy_path, fileName) != 0) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed because the file could not be found.\n");
        }
        return -1;
    }

    return gameSoundChannelPoolPlay(&pipboyChannelPool, path, (int)(gSpeechVolume * 0.69), nullptr);
}

void pipboySoundStop()
{
    gameSoundChannelPoolStopAll(&pipboyChannelPool);
}

// 0x45108C
int _gsound_play_sfx_file_volume(const char* a1, int a2)
{
    Sound* v1;

    if (!gGameSoundInitialized) {
        return -1;
    }

    if (!gSoundEffectsEnabled) {
        return -1;
    }

    v1 = soundEffectLoadWithVolume(a1, nullptr, a2);
    if (v1 == nullptr) {
        return -1;
    }

    soundPlay(v1);

    return 0;
}

// 0x4510DC
Sound* soundEffectLoad(const char* name, Object* object)
{
    if (!gGameSoundInitialized) {
        return nullptr;
    }

    if (!gSoundEffectsEnabled) {
        return nullptr;
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("Loading sound file %s%s...", name, ".ACM");
    }

    if (_gsound_active_effect_counter >= audioChannelsGetCount(AUDIO_CHANNEL_SFX)) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed because there are already %d active effects.\n", _gsound_active_effect_counter);
        }

        return nullptr;
    }

    Sound* sound = _gsound_get_sound_ready_for_effect();
    if (sound == nullptr) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed.\n");
        }

        return nullptr;
    }

    ++_gsound_active_effect_counter;

    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%s%s%s", _sound_sfx_path, name, ".ACM");

    if (soundLoad(sound, path) == SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("succeeded.\n");
        }

        return sound;
    }

    if (object != nullptr) {
        if (FrmId(object).objectType() == OBJ_TYPE_CRITTER && (name[0] == 'H' || name[0] == 'N')) {
            char v9 = name[1];
            if (v9 == 'A' || v9 == 'F' || v9 == 'M') {
                if (v9 == 'A') {
                    if (critterGetStat(object, STAT_GENDER)) {
                        v9 = 'F';
                    } else {
                        v9 = 'M';
                    }
                }
            }

            snprintf(path, sizeof(path), "%sH%cXXXX%s%s", _sound_sfx_path, v9, name + 6, ".ACM");

            if (gGameSoundDebugEnabled) {
                debugPrint("trying %s ", path + strlen(_sound_sfx_path));
            }

            if (soundLoad(sound, path) == SOUND_NO_ERROR) {
                if (gGameSoundDebugEnabled) {
                    debugPrint("succeeded (with alias).\n");
                }

                return sound;
            }

            if (v9 == 'F') {
                snprintf(path, sizeof(path), "%sHMXXXX%s%s", _sound_sfx_path, name + 6, ".ACM");

                if (gGameSoundDebugEnabled) {
                    debugPrint("trying %s ", path + strlen(_sound_sfx_path));
                }

                if (soundLoad(sound, path) == SOUND_NO_ERROR) {
                    if (gGameSoundDebugEnabled) {
                        debugPrint("succeeded (with male alias).\n");
                    }

                    return sound;
                }
            }
        }
    }

    if (strncmp(name, "MALIEU", 6) == 0 || strncmp(name, "MAMTN2", 6) == 0) {
        snprintf(path, sizeof(path), "%sMAMTNT%s%s", _sound_sfx_path, name + 6, ".ACM");

        if (gGameSoundDebugEnabled) {
            debugPrint("trying %s ", path + strlen(_sound_sfx_path));
        }

        if (soundLoad(sound, path) == SOUND_NO_ERROR) {
            if (gGameSoundDebugEnabled) {
                debugPrint("succeeded (with alias).\n");
            }

            return sound;
        }
    }

    --_gsound_active_effect_counter;

    soundDelete(sound);

    if (gGameSoundDebugEnabled) {
        debugPrint("failed.\n");
    }

    return nullptr;
}

// 0x45145C
Sound* soundEffectLoadWithVolume(const char* name, Object* object, int volume)
{
    Sound* sound = soundEffectLoad(name, object);

    if (sound != nullptr) {
        soundSetVolume(sound, (volume * gSoundEffectsVolume) / VOLUME_MAX);
    }

    return sound;
}

// 0x45148C
void soundEffectDelete(Sound* sound)
{
    if (!gGameSoundInitialized) {
        return;
    }

    if (!gSoundEffectsEnabled) {
        return;
    }

    if (soundIsPlaying(sound)) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Trying to manually delete a sound effect after it has started playing.\n");
        }
        return;
    }

    if (soundDelete(sound) != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Unable to delete sound effect -- active effect counter may get out of sync.\n");
        }
        return;
    }

    --_gsound_active_effect_counter;
}

// 0x4514F0
int _gsnd_anim_sound(Sound* sound, void* a2)
{
    if (!gGameSoundInitialized) {
        return 0;
    }

    if (!gSoundEffectsEnabled) {
        return 0;
    }

    if (sound == nullptr) {
        return 0;
    }

    soundPlay(sound);

    return 0;
}

// 0x451510
int soundEffectPlay(Sound* sound)
{
    if (!gGameSoundInitialized) {
        return -1;
    }

    if (!gSoundEffectsEnabled) {
        return -1;
    }

    if (sound == nullptr) {
        return -1;
    }

    soundPlay(sound);

    return 0;
}

// Probably returns volume dependending on the distance between the specified
// object and dude.
//
// 0x451534
int _gsound_compute_relative_volume(Object* obj)
{
    int v3;
    Object* v7;
    Rect v12;
    Rect v14;
    Rect iso_win_rect;
    int distance;
    int perception;

    v3 = 0x7FFF;

    if (obj) {
        ObjectType type = FrmId(obj).objectType();
        if (type == OBJ_TYPE_ITEM || type == OBJ_TYPE_CRITTER || type == OBJ_TYPE_SCENERY) {
            v7 = objectGetOwner(obj);
            if (!v7) {
                v7 = obj;
            }

            objectGetRect(v7, &v14);

            windowGetRect(gIsoWindow, &iso_win_rect);

            if (rectIntersection(&v14, &iso_win_rect, &v12) == -1) {
                distance = objectGetDistanceBetween(v7, gDude);
                perception = critterGetStat(gDude, STAT_PERCEPTION);
                if (distance > perception) {
                    if (distance < 2 * perception) {
                        v3 = 0x7FFF - 0x5554 * (distance - perception) / perception;
                    } else {
                        v3 = 0x2AAA;
                    }
                } else {
                    v3 = 0x7FFF;
                }
            }
        }
    }

    return v3;
}

// sfx_build_char_name
// 0x451604
char* sfxBuildCharName(Object* a1, AnimationType anim, CharacterSoundEffect soundEffect)
{
    char artName[ART_NAME_SIZE];
    char weaponCode;
    char animationCode;

    const FrmId frmId = FrmId(a1);
    if (artCopyFileName(frmId, artName) == -1) {
        return nullptr;
    }

    // weapon animation and character sound effect is being mishmashed together within code
    WeaponAnimation weaponAnimation = weaponAnimationIsValid(static_cast<int>(soundEffect)) ? static_cast<WeaponAnimation>(soundEffect) : WeaponAnimation::None;

    if (anim == ANIM_TAKE_OUT) {
        if (_art_get_code(anim, weaponAnimation, &weaponCode, &animationCode) == -1) {
            return nullptr;
        }
    } else {
        if (_art_get_code(anim, frmId.weaponAnimation(), &weaponCode, &animationCode) == -1) {
            return nullptr;
        }
    }

    // TODO: Check.
    if (anim == ANIM_FALL_FRONT || anim == ANIM_FALL_BACK) {
        if (soundEffect == CharacterSoundEffect::PassOut) {
            weaponCode = 'Y';
        } else if (soundEffect == CharacterSoundEffect::Die) {
            weaponCode = 'Z';
        }
    } else if ((anim == ANIM_THROW_PUNCH || anim == ANIM_KICK_LEG) && soundEffect == CharacterSoundEffect::Contact) {
        weaponCode = 'Z';
    }

    snprintf(_sfx_file_name, sizeof(_sfx_file_name), "%s%c%c", artName, weaponCode, animationCode);
    compat_strupr(_sfx_file_name);
    return _sfx_file_name;
}

// sfx_build_ambient_name
// 0x4516F0
char* gameSoundBuildAmbientSoundEffectName(const char* a1)
{
    snprintf(_sfx_file_name, sizeof(_sfx_file_name), "A%6s%1d", a1, 1);
    compat_strupr(_sfx_file_name);
    return _sfx_file_name;
}

// sfx_build_interface_name
// 0x451718
char* gameSoundBuildInterfaceName(const char* a1)
{
    snprintf(_sfx_file_name, sizeof(_sfx_file_name), "N%6s%1d", a1, 1);
    compat_strupr(_sfx_file_name);
    return _sfx_file_name;
}

// sfx_build_weapon_name
// 0x451760
char* sfxBuildWeaponName(WeaponSoundEffect effectType, Object* weapon, HitMode hitMode, Object* target)
{
    int soundVariant = 1;
    char materialCode;
    char weaponSoundCode = weaponGetSoundId(weapon);
    int lookupIndex = static_cast<int>(effectType);
    char effectTypeCode = weaponSoundEffectIsValid(lookupIndex) ? _snd_lookup_weapon_type[lookupIndex] : _snd_lookup_weapon_type[0];

    if (effectType != WeaponSoundEffect::Ready
        && effectType != WeaponSoundEffect::OutOfAmmo) {
        if (hitMode != HIT_MODE_LEFT_WEAPON_PRIMARY
            && hitMode != HIT_MODE_RIGHT_WEAPON_PRIMARY
            && hitMode != HIT_MODE_PUNCH) {
            soundVariant = 2;
        }
    }

    DamageType damageType = weaponGetDamageType(nullptr, weapon);

    // SFALL
    if (effectTypeCode != 'H' || target == nullptr || damageType == explosionGetDamageType() || damageType == DAMAGE_TYPE_PLASMA || damageType == DAMAGE_TYPE_EMP) {
        materialCode = 'X';
    } else {
        MaterialType material;
        Proto* proto;
        switch (FrmId(target).objectType()) {
        case OBJ_TYPE_ITEM:
            protoGetProto(target, &proto);
            material = proto->item.material;
            break;
        case OBJ_TYPE_SCENERY:
            protoGetProto(target, &proto);
            material = proto->scenery.material;
            break;
        case OBJ_TYPE_WALL:
            protoGetProto(target, &proto);
            material = proto->wall.material;
            break;
        default:
            material = MATERIAL_TYPE_INVALID;
            break;
        }

        switch (material) {
        case MATERIAL_TYPE_GLASS:
        case MATERIAL_TYPE_METAL:
        case MATERIAL_TYPE_PLASTIC:
            materialCode = 'M';
            break;
        case MATERIAL_TYPE_WOOD:
            materialCode = 'W';
            break;
        case MATERIAL_TYPE_DIRT:
        case MATERIAL_TYPE_STONE:
        case MATERIAL_TYPE_CEMENT:
            materialCode = 'S';
            break;
        default:
            materialCode = 'F';
            break;
        }
    }

    snprintf(_sfx_file_name, sizeof(_sfx_file_name), "W%c%c%1d%cXX%1d", effectTypeCode, weaponSoundCode, soundVariant, materialCode, 1);
    compat_strupr(_sfx_file_name);
    return _sfx_file_name;
}

// sfx_build_scenery_name
// 0x451898
char* sfxBuildSceneryName(SoundEffectActionType actionType, ScenerySoundEffect action, const char* name)
{
    char actionTypeCode = actionType == SoundEffectActionType::Passive ? 'P' : 'A';
    int lookupIndex = static_cast<int>(action);
    char actionCode = scenerySoundEffectIsValid(lookupIndex) ? _snd_lookup_scenery_action[lookupIndex] : _snd_lookup_scenery_action[0];

    snprintf(_sfx_file_name, sizeof(_sfx_file_name), "S%c%c%4s%1d", actionTypeCode, actionCode, name, 1);
    compat_strupr(_sfx_file_name);

    return _sfx_file_name;
}

// sfx_build_open_name
// 0x4518D
char* sfxBuildOpenName(Object* object, ScenerySoundEffect action)
{
    int lookupIndex = static_cast<int>(action);
    char actionCode = scenerySoundEffectIsValid(lookupIndex) ? _snd_lookup_scenery_action[lookupIndex] : _snd_lookup_scenery_action[0];

    if (FrmId(object).objectType() == OBJ_TYPE_SCENERY) {
        char scenerySoundId;
        Proto* proto;
        if (protoGetProto(object, &proto) != -1) {
            scenerySoundId = proto->scenery.soundId;
        } else {
            scenerySoundId = 'A';
        }
        snprintf(_sfx_file_name, sizeof(_sfx_file_name), "S%cDOORS%c", actionCode, scenerySoundId);
    } else {
        Proto* proto;
        protoGetProto(object, &proto);
        snprintf(_sfx_file_name, sizeof(_sfx_file_name), "I%cCNTNR%c", actionCode, proto->item.soundId);
    }
    compat_strupr(_sfx_file_name);
    return _sfx_file_name;
}

// 0x451970
void _gsound_red_butt_press(int btn, int keyCode)
{
    soundPlayFile("ib1p1xx1");
}

// 0x451978
void _gsound_red_butt_release(int btn, int keyCode)
{
    soundPlayFile("ib1lu1x1");
}

// 0x451980
void _gsound_toggle_butt_press_(int btn, int keyCode)
{
    soundPlayFile("toggle");
}

// 0x451988
void _gsound_med_butt_press(int btn, int keyCode)
{
    soundPlayFile("ib2p1xx1");
}

// 0x451990
void _gsound_med_butt_release(int btn, int keyCode)
{
    soundPlayFile("ib2lu1x1");
}

// 0x451998
void _gsound_lrg_butt_press(int btn, int keyCode)
{
    soundPlayFile("ib3p1xx1");
}

// 0x4519A0
void _gsound_lrg_butt_release(int btn, int keyCode)
{
    soundPlayFile("ib3lu1x1");
}

// 0x4519A8
int soundPlayFile(const char* name)
{
    if (!gGameSoundInitialized) {
        return -1;
    }

    if (!gSoundEffectsEnabled) {
        return -1;
    }

    Sound* sound = soundEffectLoad(name, nullptr);
    if (sound == nullptr) {
        return -1;
    }

    soundPlay(sound);

    return 0;
}

// 0x451A00
void _gsound_bkg_proc()
{
    soundContinueAll();
}

// 0x451A08
int gameSoundFileOpen(const char* fname, AudioFileInfo* info, bool* isMemoryBackedPtr)
{
    File* stream = fileOpen(fname, "rb");
    if (stream == nullptr) {
        return -1;
    }

    return ptrToInt(stream);
}

// NOTE: Collapsed.
//
// 0x451A1C
long _gsound_write_()
{
    return -1;
}

// NOTE: Uncollapsed 0x451A1C.
//
// The purpose of this function is unknown. It simply returns -1 without
// actually telling position. This function is used for all game sounds -
// background music, speech, and sound effects. There is another function
// [gameSoundFileTell] which actually provides position.
long gameSoundFileTellNotImplemented(int fileHandle)
{
    return _gsound_write_();
}

// NOTE: Uncollapsed 0x451A1C.
int gameSoundFileWrite(int fileHandle, const void* buf, unsigned int size)
{
    return _gsound_write_();
}

// 0x451A24
int gameSoundFileClose(int fileHandle)
{
    if (fileHandle == -1) {
        return -1;
    }

    return fileClose((File*)intToPtr(fileHandle, true));
}

// 0x451A30
int gameSoundFileRead(int fileHandle, void* buffer, unsigned int size)
{
    if (fileHandle == -1) {
        return -1;
    }

    return fileRead(buffer, 1, size, (File*)intToPtr(fileHandle));
}

// 0x451A4C
long gameSoundFileSeek(int fileHandle, long offset, int origin)
{
    if (fileHandle == -1) {
        return -1;
    }

    if (fileSeek((File*)intToPtr(fileHandle), offset, origin) != 0) {
        return -1;
    }

    return fileTell((File*)intToPtr(fileHandle));
}

// 0x451A70
long gameSoundFileTell(int handle)
{
    if (handle == -1) {
        return -1;
    }

    return fileTell((File*)intToPtr(handle));
}

// 0x451A7C
long gameSoundFileGetSize(int handle)
{
    if (handle == -1) {
        return -1;
    }

    return fileGetSize((File*)intToPtr(handle));
}

// 0x451A88
bool gameSoundIsCompressed(char* filePath)
{
    return true;
}

// 0x451A90
void speechCallback(void* userData, SoundCallbackEvent event)
{
    if (event == SOUND_CALLBACK_EVENT_DONE) {
        gSpeechSound = nullptr;

        if (gSpeechEndCallback) {
            gSpeechEndCallback();
        }
    }
}

// 0x451AB0
void backgroundSoundCallback(void* userData, SoundCallbackEvent event)
{
    if (event == SOUND_CALLBACK_EVENT_DONE) {
        gBackgroundSound = nullptr;

        if (gBackgroundSoundEndCallback) {
            gBackgroundSoundEndCallback();
        }
    }
}

// 0x451AD0
void soundEffectCallback(void* userData, SoundCallbackEvent event)
{
    if (event == SOUND_CALLBACK_EVENT_DONE) {
        --_gsound_active_effect_counter;
    }
}

// 0x451ADC
// storageType relates to sound type
// loopingMode relates to sound flags
int _gsound_background_allocate(Sound** soundPtr, GameSoundStorageType storageType, GameSoundLoopingMode loopingMode)
{
    SoundFlags soundFlags = SOUND_FLAG_0x02 | SOUND_16BIT;
    SoundType type = SOUND_TYPE_NONE;
    if (storageType == GameSoundStorageType::Memory) {
        type |= SOUND_TYPE_MEMORY;
    } else if (storageType == GameSoundStorageType::Stream) {
        type |= SOUND_TYPE_STREAMING;
    }

    if (loopingMode == GameSoundLoopingMode::NoLoop) {
        type |= SOUND_TYPE_FIRE_AND_FORGET;
    } else if (loopingMode == GameSoundLoopingMode::Loop) {
        soundFlags |= SOUND_LOOPING;
    }

    Sound* sound = soundAllocate(type, soundFlags);
    if (sound == nullptr) {
        return -1;
    }

    *soundPtr = sound;

    return 0;
}

// 0x451B30 gsound_background_find_with_copy
// CE: replace use of audioFile with newer audio system, and avoid the need to copy files from
// music_path2 -> music_path1
// Note: .wav and .ogg files are memory-backed even if streaming is requested.
int gameSoundFindBackgroundSoundPath(char* dest, const char* src)
{
    if (gGameSoundDebugEnabled) {
        debugPrint(" finding background sound ");
    }

    static constexpr const char* kMusicExtensions[] = {
        ".ACM",
        ".acm",
        ".WAV",
        ".wav",
        ".OGG",
        ".ogg",
    };

    const char* paths[] = {
        _sound_music_path1,
        _sound_music_path2,
    };

    char path[COMPAT_MAX_PATH + 1];
    for (int pathIndex = 0; pathIndex < 2; pathIndex++) {
        const char* basePath = paths[pathIndex];
        for (const char* extension : kMusicExtensions) {
            size_t len = strlen(src) + strlen(extension);
            if (strlen(basePath) + len > COMPAT_MAX_PATH) {
                if (gGameSoundDebugEnabled) {
                    debugPrint("Full background path too long.\n");
                }

                return -1;
            }

            snprintf(path, sizeof(path), "%s%s%s", basePath, src, extension);
            int fileSize;
            if (dbGetFileSize(path, &fileSize) == 0) {
                strncpy(dest, path, COMPAT_MAX_PATH);
                dest[COMPAT_MAX_PATH] = '\0';
                return 0;
            }
        }

        if (pathIndex == 0 && gGameSoundDebugEnabled) {
            debugPrint("in 2nd path ");
        }
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("-- find failed ");
    }

    return -1;
}

// 0x451F94
int gameSoundFindSpeechSoundPath(char* dest, const char* src)
{
    char path[COMPAT_MAX_PATH];

    if (strlen(_sound_speech_path) + strlen(".acm") > COMPAT_MAX_PATH) {
        if (gGameSoundDebugEnabled) {
            // FIXME: The message is wrong (notes background path, but here
            // we're dealing with speech path).
            debugPrint("Full background path too long.\n");
        }

        return -1;
    }

    if (gGameSoundDebugEnabled) {
        debugPrint(" finding speech sound ");
    }

    snprintf(path, sizeof(path), "%s%s%s", _sound_speech_path, src, ".ACM");

    // Check for existence by getting file size.
    int fileSize;
    if (dbGetFileSize(path, &fileSize) == 0) {
        strncpy(dest, path, COMPAT_MAX_PATH);
        dest[COMPAT_MAX_PATH] = '\0';
        return 0;
    }

    // Mods often put each NPC's speech in its own subfolder, like the base
    // game does for dialogue heads. We have no head to name that folder
    // after here, and can't guess it from the filename either (an NPC named
    // "AHS-7" has lines like "ahs71.acm" in an "ahs7\" folder, so trimming
    // trailing digits would cut off part of the name). Just search one
    // folder level down for a match instead of guessing.
    //
    // Loose folders on disk have to be listed first and checked one by one,
    // because the OS file search does not expand a wildcard in the middle of
    // a path.
    char pattern[COMPAT_MAX_PATH];
    snprintf(pattern, sizeof(pattern), "%s*", _sound_speech_path);

    XList xlist = {};
    if (xlistInitDirectories(pattern, &xlist)) {
        for (int index = 0; index < xlist.fileNamesLength; index++) {
            snprintf(path, sizeof(path), "%s\\%s%s", xlist.fileNames[index], src, ".ACM");
            if (dbGetFileSize(path, &fileSize) == 0) {
                strncpy(dest, path, COMPAT_MAX_PATH);
                dest[COMPAT_MAX_PATH] = '\0';
                xlistFree(&xlist);
                return 0;
            }
        }
        xlistFree(&xlist);
    }

    // .dat files store full paths, so a wildcard in the middle of the path
    // matches there directly.
    snprintf(pattern, sizeof(pattern), "%s*\\%s%s", _sound_speech_path, src, ".ACM");

    xlist = {};
    if (xlistInit(pattern, &xlist)) {
        if (xlist.fileNamesLength > 0) {
            strncpy(dest, xlist.fileNames[0], COMPAT_MAX_PATH);
            dest[COMPAT_MAX_PATH] = '\0';
            xlistFree(&xlist);
            return 0;
        }
        xlistFree(&xlist);
    }

    if (gGameSoundDebugEnabled) {
        debugPrint("-- find failed ");
    }

    return -1;
}

// Looks for [name].ACM in [directory] (ending with a backslash) and copies
// the path into [dest], which must hold COMPAT_MAX_PATH + 1 chars.
static int gameSoundFindAcmFile(char* dest, const char* directory, const char* name)
{
    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%s%s%s", directory, name, ".ACM");

    int fileSize;
    if (dbGetFileSize(path, &fileSize) != 0) {
        return -1;
    }

    strncpy(dest, path, COMPAT_MAX_PATH);
    dest[COMPAT_MAX_PATH] = '\0';
    return 0;
}

// 0x4520EC
int backgroundSoundPlay()
{
    int result;

    if (gGameSoundDebugEnabled) {
        debugPrint(" playing ");
    }

    if (_gsound_background_fade) {
        soundSetVolume(gBackgroundSound, 1);
        result = _soundFade(gBackgroundSound, 2000, (int)(gMusicVolume * 0.94));
    } else {
        soundSetVolume(gBackgroundSound, (int)(gMusicVolume * 0.94));
        result = soundPlay(gBackgroundSound);
    }

    if (result != 0) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Unable to play background sound.\n");
        }

        result = -1;
    }

    return result;
}

// 0x45219C
int speechPlay()
{
    if (gGameSoundDebugEnabled) {
        debugPrint(" playing ");
    }

    soundSetVolume(gSpeechSound, (int)(gSpeechVolume * 0.69));

    if (soundPlay(gSpeechSound) != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Unable to play speech sound.\n");
        }

        return -1;
    }

    return 0;
}

// TODO: Refactor to use Settings.
//
// 0x452208
int _gsound_get_music_path(char** out_value, const char* key)
{
    size_t len;
    char* copy;
    char* value;

    if (!configGetString(&gGameConfig, GAME_CONFIG_SOUND_KEY, key, &value)) {
        *out_value = internal_strdup(_aSoundMusic_0);
        return 0;
    }

    len = strlen(value);

    if (value[len - 1] == '\\' || value[len - 1] == '/') {
        *out_value = internal_strdup(value);
        return 0;
    }

    copy = (char*)internal_malloc(len + 2);
    if (copy == nullptr) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Out of memory in gsound_get_music_path.\n");
        }
        return -1;
    }

    strcpy(copy, value);
    copy[len] = '\\';
    copy[len + 1] = '\0';

    if (!configSetString(&gGameConfig, GAME_CONFIG_SOUND_KEY, key, copy)) {
        internal_free(copy);

        if (gGameSoundDebugEnabled) {
            debugPrint("config_set_string failed in gsound_music_path.\n");
        }

        return -1;
    }

    if (!configGetString(&gGameConfig, GAME_CONFIG_SOUND_KEY, key, &value)) {
        internal_free(copy);

        if (gGameSoundDebugEnabled) {
            debugPrint("config_get_string failed in gsound_music_path.\n");
        }

        return -1;
    }

    internal_free(copy);

    *out_value = internal_strdup(value);
    return 0;
}

// 0x452378
Sound* _gsound_get_sound_ready_for_effect()
{
    SoundError rc;

    Sound* sound = soundAllocate(SOUND_TYPE_MEMORY | SOUND_TYPE_FIRE_AND_FORGET, SOUND_FLAG_0x02 | SOUND_16BIT);
    if (sound == nullptr) {
        if (gGameSoundDebugEnabled) {
            debugPrint(" Can't allocate sound for effect. ");
        }

        if (gGameSoundDebugEnabled) {
            debugPrint("soundAllocate returned: %s\n", soundGetLastErrorDescription());
        }

        return nullptr;
    }

    if (soundEffectsCacheInitialized()) {
        rc = soundSetFileIO(sound, soundEffectsCacheFileOpen, soundEffectsCacheFileClose, soundEffectsCacheFileRead, soundEffectsCacheFileWrite, soundEffectsCacheFileSeek, soundEffectsCacheFileTell, soundEffectsCacheFileLength);
    } else {
        rc = soundSetFileIO(sound, audioOpen, audioClose, audioRead, nullptr, audioSeek, gameSoundFileTellNotImplemented, audioGetSize);
    }

    if (rc != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Can't set file IO on sound effect.\n");
        }

        if (gGameSoundDebugEnabled) {
            debugPrint("soundSetFileIO returned: %d, %s\n", rc, soundGetErrorDescription(rc));
        }

        soundDelete(sound);

        return nullptr;
    }

    rc = soundSetCallback(sound, soundEffectCallback, nullptr);
    if (rc != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("failed because the callback could not be set.\n");
        }

        if (gGameSoundDebugEnabled) {
            debugPrint("soundSetCallback returned: %d, %s\n", rc, soundGetErrorDescription(rc));
        }

        soundDelete(sound);

        return nullptr;
    }

    soundSetVolume(sound, gSoundEffectsVolume);

    return sound;
}

static void gameSoundChannelPoolInit(GameSoundChannelPool* pool, AudioChannelType type)
{
    pool->slots.assign(audioChannelsGetCount(type), GameSoundChannelSlot());
    pool->nextSerial = 0;
}

static void gameSoundChannelPoolStopAll(GameSoundChannelPool* pool)
{
    for (GameSoundChannelSlot& slot : pool->slots) {
        if (slot.sound != nullptr) {
            Sound* sound = slot.sound;
            slot.sound = nullptr;
            soundDelete(sound);
        }
        slot.speaker = nullptr;
    }
}

static void gameSoundChannelPoolSetVolume(GameSoundChannelPool* pool, int volume)
{
    for (GameSoundChannelSlot& slot : pool->slots) {
        if (slot.sound != nullptr) {
            soundSetVolume(slot.sound, volume);
        }
    }
}

// Plays [path] on a free channel of [pool]. If every channel is busy, the
// oldest sound is stopped to make room, since the newest line is usually the
// one that matters. A [speaker] has at most one line playing: a new line
// from the same speaker replaces the old one, so clicking an NPC over and
// over does not stack its lines on top of each other.
static int gameSoundChannelPoolPlay(GameSoundChannelPool* pool, const char* path, int volume, Object* speaker)
{
    GameSoundChannelSlot* target = nullptr;

    if (speaker != nullptr) {
        for (GameSoundChannelSlot& slot : pool->slots) {
            if (slot.sound != nullptr && slot.speaker == speaker) {
                target = &slot;
                break;
            }
        }
    }

    if (target == nullptr) {
        for (GameSoundChannelSlot& slot : pool->slots) {
            if (slot.sound == nullptr) {
                target = &slot;
                break;
            }

            if (target == nullptr || slot.serial < target->serial) {
                target = &slot;
            }
        }
    }

    if (target == nullptr) {
        return -1;
    }

    if (target->sound != nullptr) {
        Sound* evicted = target->sound;
        target->sound = nullptr;
        target->speaker = nullptr;
        soundDelete(evicted);
    }

    GameSoundLoadOptions loadOptions = {
        GameSoundReadLimitMode::LimitAfter,
        GameSoundStorageType::Stream,
        GameSoundLoopingMode::NoLoop,
        0,
        gameSoundChannelSlotCallback,
        target,
    };

    Sound* sound = nullptr;
    if (gameSoundLoadSound(&sound, path, &gGameSoundAudioIO, &loadOptions) != 0) {
        return -1;
    }

    soundSetVolume(sound, volume);

    if (soundPlay(sound) != SOUND_NO_ERROR) {
        if (gGameSoundDebugEnabled) {
            debugPrint("Unable to play pooled sound %s.\n", path);
        }
        soundDelete(sound);
        return -1;
    }

    target->sound = sound;
    target->serial = pool->nextSerial++;
    target->speaker = speaker;

    return 0;
}

// Moves the sound [serial] of [pool] to [speaker] if it is still playing. Any
// other sound [speaker] has in the pool is stopped, the same rule
// gameSoundChannelPoolPlay applies when it starts a line.
static void gameSoundChannelPoolSetSpeaker(GameSoundChannelPool* pool, unsigned int serial, Object* speaker)
{
    GameSoundChannelSlot* target = nullptr;
    for (GameSoundChannelSlot& slot : pool->slots) {
        if (slot.sound != nullptr && slot.serial == serial) {
            target = &slot;
            break;
        }
    }

    if (target == nullptr || target->speaker == speaker) {
        return;
    }

    if (speaker != nullptr) {
        for (GameSoundChannelSlot& slot : pool->slots) {
            if (&slot != target && slot.sound != nullptr && slot.speaker == speaker) {
                Sound* evicted = slot.sound;
                slot.sound = nullptr;
                slot.speaker = nullptr;
                soundDelete(evicted);
            }
        }
    }

    target->speaker = speaker;
}

static void gameSoundChannelSlotCallback(void* userData, SoundCallbackEvent event)
{
    if (event == SOUND_CALLBACK_EVENT_DONE) {
        GameSoundChannelSlot* slot = static_cast<GameSoundChannelSlot*>(userData);
        slot->sound = nullptr;
        slot->speaker = nullptr;
    }
}

// gsound_setup_paths
// 0x452518
int _gsound_setup_paths()
{
    // TODO: Incomplete.

    return 0;
}

// 0x452628
int _gsound_sfx_q_start()
{
    return ambientSoundEffectEventProcess(nullptr, nullptr);
}

// 0x452634
int ambientSoundEffectEventProcess(Object* a1, void* data)
{
    queueClearByEventType(EVENT_TYPE_GSOUND_SFX_EVENT, nullptr);

    AmbientSoundEffectEvent* soundEffectEvent = (AmbientSoundEffectEvent*)data;
    int ambientSoundEffectIndex = -1;
    if (soundEffectEvent != nullptr) {
        ambientSoundEffectIndex = soundEffectEvent->ambientSoundEffectIndex;
    } else {
        if (wmSfxMaxCount() > 0) {
            ambientSoundEffectIndex = wmSfxRollNextIdx();
        }
    }

    AmbientSoundEffectEvent* nextSoundEffectEvent = (AmbientSoundEffectEvent*)internal_malloc(sizeof(*nextSoundEffectEvent));
    if (nextSoundEffectEvent == nullptr) {
        return -1;
    }

    if (gMapHeader.name[0] == '\0') {
        return 0;
    }

    int delay = 10 * randomBetween(15, 20);
    if (wmSfxMaxCount() > 0) {
        nextSoundEffectEvent->ambientSoundEffectIndex = wmSfxRollNextIdx();
        if (queueAddEvent(delay, nullptr, nextSoundEffectEvent, EVENT_TYPE_GSOUND_SFX_EVENT) == -1) {
            return -1;
        }
    }

    if (isInCombat()) {
        ambientSoundEffectIndex = -1;
    }

    if (ambientSoundEffectIndex != -1) {
        char* fileName;
        if (wmSfxIdxName(ambientSoundEffectIndex, &fileName) == 0) {
            int v7 = _get_bk_time();
            if (getTicksBetween(v7, _lastTime_1) >= 5000) {
                if (soundPlayFile(fileName) == -1) {
                    debugPrint("\nGsound: playing ambient map sfx: %s.  FAILED", fileName);
                } else {
                    debugPrint("\nGsound: playing ambient map sfx: %s", fileName);
                }
            }
            _lastTime_1 = v7;
        }
    }

    return 0;
}

} // namespace fallout
