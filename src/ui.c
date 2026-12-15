#include "ui.h"
#include "drawing.h"
#include "render.h"
#include <stdio.h>
static const SDL_Rect button = {598, 340, 244, 55};

SDL_bool ui_button_contains(int x, int y) {
    SDL_Point point = {x, y};
    return SDL_PointInRect(&point, &button);
}
static void die(SDL_Renderer *renderer, int face) {
    box(renderer, 642, 144, 104, 104, 0xf4f4f4);
    if (face % 2)
        circle(renderer, 694, 196, 8, ink);
    if (face >= 2) {
        circle(renderer, 665, 167, 8, ink);
        circle(renderer, 723, 225, 8, ink);
    }
    if (face >= 4) {
        circle(renderer, 723, 167, 8, ink);
        circle(renderer, 665, 225, 8, ink);
    }
    if (face == 6) {
        circle(renderer, 665, 196, 8, ink);
        circle(renderer, 723, 196, 8, ink);
    }
}
void ui_draw(SDL_Renderer *renderer, const GameState *game) {
    char buf[256];
    const GameMap *map=&game->map;
    int last_player = game->turn.order[0];
    int face = game->turn.roll_values[last_player];
    label(renderer, 38, 34, "SUGOROKU", 6, ink);
    box(renderer, 560, 0, 320, WINDOW_HEIGHT, 0xffffff);
    snprintf(buf, sizeof buf, "TURN %02d", game->turn.turn_number);
    label(renderer, 598, 42, buf, 3, 0x333333);
    snprintf(buf, sizeof buf, "TILE %02d / %d", map->vehicle_position + 1,
             BOARD_TILE_COUNT);
    label(renderer, 598, 84, buf, 3, 0x333333);
    if (game->scene.selected_player_count > 1) {
        int rolled=0;
        for(int i=0;i<game->scene.selected_player_count;i++)rolled+=game->turn.has_rolled[i];
        snprintf(buf,sizeof buf,"ROLLED %d / %d",rolled,game->scene.selected_player_count);
        label(renderer, 598, 112, buf, 3, 0x333333);
    }
    die(renderer, face ? face : 1);
    label(renderer, 598, 282,
          game->scene.current == SCENE_RESULT ? "GOAL REACHED"
          : game->turn.phase == PHASE_MOVE    ? "MOVING"
                                              : "READY",
          3, 0x333333);
    box(renderer, button.x, button.y, button.w, button.h,
        game->turn.phase == PHASE_MOVE ? 0xeeeeee : 0xe0e0e0);
    label(renderer, 619, 358,
          game->scene.current == SCENE_RESULT ? "PLAY AGAIN" : "ROLL DICE", 4, ink);
    label(renderer, 598, 419, "SPACE OR CLICK", 2, 0x333333);
}
