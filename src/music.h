#ifndef MUSIC_H
#define MUSIC_H
typedef enum {
    MUSIC_SILENT=-1,
    MUSIC_START, MUSIC_OPTION, MUSIC_MAP,
    MUSIC_MINI_EXPLANATION, MUSIC_MINI_PLAY, MUSIC_BATTLE, MUSIC_BOSS,
    MUSIC_COUNT
} Music;
typedef enum {SE_START,SE_FOCUS,SE_MODE,SE_MOVE,SE_COUNT} SoundEffect;
void music_init(void);
void music_set_volume(int bgm_percent,int se_percent);
void music_select(Music track);
void music_effect(SoundEffect effect);
void music_close(void);
#endif
