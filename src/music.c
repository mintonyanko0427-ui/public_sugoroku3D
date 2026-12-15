#include "music.h"
#include <SDL.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>

typedef struct {
    Uint8 *data;
    Uint32 length;
} MusicTrack;

static SDL_AudioDeviceID device;
static SDL_AudioSpec output;
static MusicTrack tracks[MUSIC_COUNT];
static MusicTrack effects[SE_COUNT];
static Uint32 effect_cursor[SE_COUNT];
static SDL_atomic_t pending_menu_effect, pending_step;
static Music current=MUSIC_SILENT;
static Uint32 position;
static bool audio_initialized;

enum { MENU_MUSIC_VOLUME=48, MENU_EFFECT_VOLUME=112, STEP_VOLUME=64, AUDIO_BUFFER_FRAMES=128 };
static int bgm_level=100,se_level=100;

void music_set_volume(int bgm_percent,int se_percent) {
    if(device)SDL_LockAudioDevice(device);
    bgm_level=SDL_max(0,SDL_min(100,bgm_percent));
    se_level=SDL_max(0,SDL_min(100,se_percent));
    if(device)SDL_UnlockAudioDevice(device);
}

static int scaled_volume(int original,int percent) {
    return (original*percent+50)/100;
}

static void play_music(void *unused,Uint8 *stream,int size) {
    (void)unused;
    int menu_effect=SDL_AtomicSet(&pending_menu_effect,0)-1;
    if(menu_effect>=0){
        /* Each menu action replaces the previous action's tail. */
        for(int i=SE_START;i<SE_MOVE;i++)effect_cursor[i]=effects[i].length;
        effect_cursor[menu_effect]=0;
    }
    if(SDL_AtomicSet(&pending_step,0))effect_cursor[SE_MOVE]=0;
    SDL_memset(stream,output.silence,(size_t)size);
    if(current!=MUSIC_SILENT && tracks[current].length){
        const MusicTrack *track=&tracks[current];
        bool menu=current==MUSIC_START || current==MUSIC_OPTION || current==MUSIC_MINI_EXPLANATION;
        int volume=scaled_volume(menu?MENU_MUSIC_VOLUME:SDL_MIX_MAXVOLUME,bgm_level);
        for(Uint32 used=0;used<(Uint32)size;){
            Uint32 available=track->length-position;
            Uint32 remaining=(Uint32)size-used;
            Uint32 chunk=remaining<available?remaining:available;
            if(volume==SDL_MIX_MAXVOLUME)SDL_memcpy(stream+used,track->data+position,chunk);
            else if(volume)SDL_MixAudioFormat(stream+used,track->data+position,output.format,chunk,volume);
            used+=chunk;
            position+=chunk;
            if(position==track->length)position=0;
        }
    }
    for(int i=0;i<SE_COUNT;i++){
        Uint32 left=effects[i].length-effect_cursor[i];
        if(!left)continue;
        Uint32 samples=left<(Uint32)size?left:(Uint32)size;
        int volume=scaled_volume(i==SE_MOVE?STEP_VOLUME:MENU_EFFECT_VOLUME,se_level);
        if(volume)SDL_MixAudioFormat(stream,effects[i].data+effect_cursor[i],output.format,samples,volume);
        effect_cursor[i]+=samples;
    }
}

static MusicTrack load_track(const char *name,const char *base) {
    char path[4096];
    SDL_AudioSpec format;
    Uint8 *wav;
    Uint32 length;
    snprintf(path,sizeof path,"%sassets/%s",base?base:"",name);
    if(!SDL_LoadWAV(path,&format,&wav,&length)){
        snprintf(path,sizeof path,"assets/%s",name);
        if(!SDL_LoadWAV(path,&format,&wav,&length))return (MusicTrack){0};
    }
    SDL_AudioCVT converter;
    int needed=SDL_BuildAudioCVT(&converter,format.format,format.channels,format.freq,
                                 output.format,output.channels,output.freq);
    if(needed==0)return (MusicTrack){wav,length};
    MusicTrack track={0};
    if(needed>0 && converter.len_mult>0 && length<=(Uint32)(INT_MAX/converter.len_mult)){
        converter.buf=SDL_malloc((size_t)length*converter.len_mult);
        if(converter.buf){
            SDL_memcpy(converter.buf,wav,length);
            converter.len=(int)length;
            if(SDL_ConvertAudio(&converter)==0)
                track=(MusicTrack){converter.buf,(Uint32)converter.len_cvt};
            else SDL_free(converter.buf);
        }
    }
    SDL_FreeWAV(wav);
    return track;
}

void music_init(void) {
    if(audio_initialized)return;
    if(SDL_InitSubSystem(SDL_INIT_AUDIO)!=0)return;
    audio_initialized=true;
    const char *backend=SDL_GetCurrentAudioDriver();
    if(backend && SDL_strcmp(backend,"pulseaudio")==0)
        SDL_setenv("PULSE_LATENCY_MSEC","12",0);
    SDL_AudioSpec desired={0};
    desired.freq=44100;desired.format=AUDIO_S16SYS;desired.channels=2;
    desired.samples=AUDIO_BUFFER_FRAMES;desired.callback=play_music;
    device=SDL_OpenAudioDevice(NULL,0,&desired,&output,SDL_AUDIO_ALLOW_ANY_CHANGE);
    if(!device){
        desired.samples=256;
        device=SDL_OpenAudioDevice(NULL,0,&desired,&output,SDL_AUDIO_ALLOW_ANY_CHANGE);
    }
    if(!device)return;

    static const char *const names[MUSIC_COUNT]={
        [MUSIC_START]="start.wav",
        [MUSIC_OPTION]="option.wav",
        [MUSIC_MAP]="monster.wav",
        [MUSIC_MINI_EXPLANATION]="mini_explanation.wav",
        [MUSIC_MINI_PLAY]="gamemusic_2.wav",
        [MUSIC_BATTLE]="gatekeeper.wav",
        [MUSIC_BOSS]="boss_battle.wav"
    };
    const char *effect_names[]={"se_start.wav","se_focus.wav","se_mode.wav","se_step.wav"};
    char *base=SDL_GetBasePath();
    for(size_t i=0;i<SDL_arraysize(names);i++){
        tracks[i]=load_track(names[i],base);
        if(!tracks[i].length)SDL_Log("Could not load BGM %s: %s",names[i],SDL_GetError());
    }
    for(int i=0;i<SE_COUNT;i++){
        effects[i]=load_track(effect_names[i],base);
        effect_cursor[i]=effects[i].length;
    }
    SDL_free(base);
    SDL_PauseAudioDevice(device,0);
}

void music_select(Music track) {
    if(!device || track==current || track<MUSIC_SILENT || track>=MUSIC_COUNT)return;
    SDL_LockAudioDevice(device);
    if(track!=current){current=track;position=0;}
    SDL_UnlockAudioDevice(device);
}

void music_effect(SoundEffect effect){
    if(!device || effect<SE_START || effect>=SE_COUNT || !effects[effect].length)return;
    if(effect==SE_MOVE)SDL_AtomicSet(&pending_step,1);
    else SDL_AtomicSet(&pending_menu_effect,effect+1);
}

void music_close(void) {
    if(device)SDL_CloseAudioDevice(device);
    device=0;
    for(size_t i=0;i<SDL_arraysize(tracks);i++){
        SDL_free(tracks[i].data);
        tracks[i]=(MusicTrack){0};
    }
    for(int i=0;i<SE_COUNT;i++){
        SDL_free(effects[i].data);
        effects[i]=(MusicTrack){0};
        effect_cursor[i]=0;
    }
    current=MUSIC_SILENT;
    position=0;
    SDL_AtomicSet(&pending_menu_effect,0);
    SDL_AtomicSet(&pending_step,0);
    if(audio_initialized)SDL_QuitSubSystem(SDL_INIT_AUDIO);
    audio_initialized=false;
}
