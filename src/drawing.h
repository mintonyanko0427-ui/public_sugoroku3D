#ifndef SUGOROKU_DRAWING_H
#define SUGOROKU_DRAWING_H
#include <SDL.h>
#include <stdbool.h>
static const unsigned paper = 0xf5f1e7, ink = 0x173e38, green = 0x257963, gold = 0xffc656,
                      white = 0xfffcf3;
static inline unsigned seat_color(int seat) {
    static const unsigned colors[] = {0x438bff, 0xe74a55, 0x48b766, 0xf2cd45};
    return colors[seat];
}

void color(SDL_Renderer *renderer, unsigned rgb);
void box(SDL_Renderer *renderer, int x, int y, int w, int h, unsigned rgb);
void circle(SDL_Renderer *renderer, int x, int y, int r, unsigned rgb);
void panel(SDL_Renderer *r,int x,int y,int w,int h,int radius,unsigned rgb);
void menu_header(SDL_Renderer *r,const char *title,unsigned theme);
void menu_footer(SDL_Renderer *r,const char *left,const char *right);
void player_badge(SDL_Renderer *r,int x,int y,int seat,bool cpu);
void drawing_player_frame(SDL_Renderer *r,int seat,SDL_Rect bounds);
void label(SDL_Renderer *renderer, int x, int y, const char *s, int scale, unsigned rgb);
void label_centered(SDL_Renderer *r,int cx,int y,const char *text,int scale,unsigned rgb);
bool drawing_text_supported(const char *text);
void draw_countdown(SDL_Renderer *r,int seconds);
void draw_battle_cue(SDL_Renderer *r,const char *title);
bool drawing_init(SDL_Renderer *renderer);
void drawing_destroy(void);
SDL_Texture *drawing_load_image(SDL_Renderer *r,const char *name);
SDL_Texture *drawing_gallery(SDL_Renderer *r,bool jobs);
#endif
