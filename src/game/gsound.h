#ifndef FALLOUT_GAME_GSOUND_H_
#define FALLOUT_GAME_GSOUND_H_

#include "game/object_types.h"
#include "int/sound.h"

namespace fallout {

typedef enum WeaponSoundEffect {
    WEAPON_SOUND_EFFECT_READY,
    WEAPON_SOUND_EFFECT_ATTACK,
    WEAPON_SOUND_EFFECT_OUT_OF_AMMO,
    WEAPON_SOUND_EFFECT_AMMO_FLYING,
    WEAPON_SOUND_EFFECT_HIT,
    WEAPON_SOUND_EFFECT_COUNT,
} WeaponSoundEffect;

typedef enum SoundEffectActionType {
    SOUND_EFFECT_ACTION_TYPE_ACTIVE,
    SOUND_EFFECT_ACTION_TYPE_PASSIVE,
} SoundEffectActionType;

typedef enum ScenerySoundEffect {
    SCENERY_SOUND_EFFECT_OPEN,
    SCENERY_SOUND_EFFECT_CLOSED,
    SCENERY_SOUND_EFFECT_LOCKED,
    SCENERY_SOUND_EFFECT_UNLOCKED,
    SCENERY_SOUND_EFFECT_USED,
    SCENERY_SOUND_EFFECT_COUNT,
} ScenerySoundEffect;

typedef enum CharacterSoundEffect {
    CHARACTER_SOUND_EFFECT_UNUSED,
    CHARACTER_SOUND_EFFECT_KNOCKDOWN,
    CHARACTER_SOUND_EFFECT_PASS_OUT,
    CHARACTER_SOUND_EFFECT_DIE,
    CHARACTER_SOUND_EFFECT_CONTACT,
} CharacterSoundEffect;

typedef enum GameSoundReadLimitMode {
    GSOUND_LOAD_NO_PLAY = 10,
    GSOUND_LIMIT_BEFORE = 11,
    GSOUND_LIMIT_AFTER = 12,
} GameSoundReadLimitMode;

typedef enum GameSoundStorageType {
    GSOUND_STORAGE_INVALID = -1,
    GSOUND_MEMORY = 13,
    GSOUND_STREAM = 14,
} GameSoundStorageType;

typedef enum GameSoundLoopingMode {
    GSOUND_LOOPING_INVALID = -1,
    GSOUND_NO_LOOP = 15,
    GSOUND_LOOP = 16,
} GameSoundLoopingMode;

typedef void(SoundEndCallback)();

int gsound_init();
void gsound_reset();
int gsound_exit();
void gsound_sfx_enable();
void gsound_sfx_disable();
int gsound_sfx_is_enabled();
int gsound_set_master_volume(int value);
int gsound_get_master_volume();
int gsound_set_sfx_volume(int value);
int gsound_get_sfx_volume();
void gsound_background_disable();
void gsound_background_enable();
int gsound_background_is_enabled();
void gsound_background_volume_set(int value);
int gsound_background_volume_get();
int gsound_background_volume_get_set(int volume);
void gsound_background_fade_set(int value);
int gsound_background_fade_get();
int gsound_background_fade_get_set(int value);
void gsound_background_callback_set(SoundEndCallback* callback);
SoundEndCallback* gsound_background_callback_get();
SoundEndCallback* gsound_background_callback_get_set(SoundEndCallback* callback);
int gsound_background_length_get();
int gsound_background_play(const char* fileName, GameSoundReadLimitMode readLimitMode, GameSoundStorageType storageType, GameSoundLoopingMode loopingMode);
int gsound_background_play_level_music(const char* fileName, GameSoundReadLimitMode readLimitMode);
int gsound_background_play_preloaded();
void gsound_background_stop();
void gsound_background_restart_last(GameSoundReadLimitMode readLimitMode);
void gsound_background_pause();
void gsound_background_unpause();
void gsound_speech_disable();
void gsound_speech_enable();
int gsound_speech_is_enabled();
void gsound_speech_volume_set(int value);
int gsound_speech_volume_get();
int gsound_speech_volume_get_set(int volume);
void gsound_speech_callback_set(SoundEndCallback* callback);
SoundEndCallback* gsound_speech_callback_get();
SoundEndCallback* gsound_speech_callback_get_set(SoundEndCallback* callback);
int gsound_speech_length_get();
int gsound_speech_play(const char* fileName, GameSoundReadLimitMode readLimitMode, GameSoundStorageType storageType, GameSoundLoopingMode loopingMode);
int gsound_speech_play_preloaded();
void gsound_speech_stop();
void gsound_speech_pause();
void gsound_speech_unpause();
int gsound_play_sfx_file_volume(const char* name, int volume);
Sound* gsound_load_sound(const char* name, Object* object);
Sound* gsound_load_sound_volume(const char* name, Object* object, int volume);
void gsound_delete_sfx(Sound* sound);
int gsnd_anim_sound(Sound* sound, void* objectPtr);
int gsound_play_sound(Sound* sound);
int gsound_compute_relative_volume(Object* obj);
char* gsnd_build_character_sfx_name(Object* object, int anim, int weaponAnimationCode);
char* gsnd_build_ambient_sfx_name(const char* name);
char* gsnd_build_interface_sfx_name(const char* name);
char* gsnd_build_weapon_sfx_name(int effectType, Object* weapon, int hitMode, Object* target);
char* gsnd_build_scenery_sfx_name(int actionType, int action, const char* name);
char* gsnd_build_open_sfx_name(Object* object, int action);
void gsound_red_butt_press(int btn, int keyCode);
void gsound_red_butt_release(int btn, int keyCode);
void gsound_toggle_butt_press(int btn, int keyCode);
void gsound_toggle_butt_release(int btn, int keyCode);
void gsound_med_butt_press(int btn, int keyCode);
void gsound_med_butt_release(int btn, int keyCode);
void gsound_lrg_butt_press(int btn, int keyCode);
void gsound_lrg_butt_release(int btn, int keyCode);
int gsound_play_sfx_file(const char* name);

} // namespace fallout

#endif /* FALLOUT_GAME_GSOUND_H_ */
