#ifndef SUGOROKU_JOB_MENU_H
#define SUGOROKU_JOB_MENU_H
#include "game_types.h"
#include "title.h"

typedef enum {
    JOB_MENU_NONE,
    JOB_MENU_CONFIRM,
    JOB_MENU_START,
    JOB_MENU_NAME_EDIT
} JobMenuAction;

typedef struct {
    int seat;
    JobKind choice;
    bool held, pending, rejected;
    bool name_focus, editing_name, name_error;
    char name[PLAYER_NAME_BYTES];
} JobMenu;

void job_menu_load_art(SDL_Renderer *renderer);
void job_menu_destroy_art(void);
JobMenuAction job_menu_input(JobMenu *menu,const GameState *game,InputState input,bool online);
void job_menu_draw(SDL_Renderer *renderer,const TitleScreen *title,const JobMenu *menu,
                   const GameState *game,bool online);

#endif
