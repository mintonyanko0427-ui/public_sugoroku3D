#ifndef SUGOROKU_TITLE_H
#define SUGOROKU_TITLE_H
#include "input.h"
#include "mini_render.h"
#include <SDL.h>
enum { TITLE_BGM, TITLE_SE, TITLE_SOUND_COUNT };
typedef struct {
    SDL_Texture *background, *logo, *button, *text[2];
    SDL_Texture *mode_background, *mode_text[2];
    SDL_Texture *room_button_green, *room_button_yellow;
    SDL_Rect destination;
    int selection;
    bool settings, previous_up, previous_down;
    int option, volume[TITLE_SOUND_COUNT], unmute[TITLE_SOUND_COUNT];
    bool fullscreen, dragging;
    int adjust;
    Uint32 repeat_at;
} TitleScreen;
bool title_init(TitleScreen *title, SDL_Renderer *renderer);
bool title_update(TitleScreen *title, SDL_Window *window, InputState input);
void title_draw(const TitleScreen *title, SDL_Renderer *renderer);
void title_draw_menu_background(const TitleScreen *title, SDL_Renderer *renderer);
void title_draw_menu_button(const TitleScreen *title, SDL_Renderer *renderer, SDL_Rect bounds);
void title_draw_room_button(const TitleScreen *title, SDL_Renderer *renderer,
                            SDL_Rect bounds, bool selected);
void title_mode_draw(const TitleScreen *title, SDL_Renderer *renderer, const MiniMenu *menu);
void title_mode_input(MiniMenu *menu, InputState *input);
void title_destroy(TitleScreen *title);
#endif
