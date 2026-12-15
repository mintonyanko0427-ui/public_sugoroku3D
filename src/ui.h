#ifndef SUGOROKU_UI_H
#define SUGOROKU_UI_H
#include "game_types.h"
#include <SDL.h>
SDL_bool ui_button_contains(int x, int y);
void ui_draw(SDL_Renderer *renderer, const GameState *game);
#endif
