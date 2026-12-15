#include "input.h"

#include "ui.h"
#include "joycon.h"

InputState input_read(void) {
    SDL_Event event;
    InputState input = {0};
    while (SDL_PollEvent(&event)) {
        if(event.type==SDL_TEXTINPUT)SDL_strlcat(input.text,event.text.text,sizeof input.text);
        if(event.type==SDL_MOUSEMOTION){input.mouse_moved=true;input.mouse_x=event.motion.x;input.mouse_y=event.motion.y;}
        if(event.type==SDL_KEYDOWN && event.key.keysym.sym==SDLK_BACKSPACE)input.erase=true;
        if (event.type == SDL_QUIT)
            input.cancel = true;
        if (event.type == SDL_KEYDOWN && !event.key.repeat) {
            SDL_Keycode key=event.key.keysym.sym;
            if(key==SDLK_LEFT)input.defense_gesture=DEFENSE_GUARD_LEFT;
            if(key==SDLK_RIGHT)input.defense_gesture=DEFENSE_GUARD_RIGHT;
            if(key==SDLK_UP)input.defense_gesture=DEFENSE_GUARD_UP;
            if(key==SDLK_DOWN)input.defense_gesture=DEFENSE_GUARD_DOWN;
            if(key==SDLK_n)input.edit_name=true;
            if(key==SDLK_RETURN || key==SDLK_KP_ENTER)input.enter=true;
            if(key==SDLK_d)input.open_items=true;
            if(key==SDLK_m || key==SDLK_PLUS || key==SDLK_KP_PLUS ||
               ((key==SDLK_EQUALS || key==SDLK_SEMICOLON) && (event.key.keysym.mod&KMOD_SHIFT)))
                input.open_map=true;
            if (event.key.keysym.sym == SDLK_a)input.prepare_dice=true;
            if (event.key.keysym.sym == SDLK_x)
                input.switch_view = true;
            if (event.key.keysym.sym == SDLK_ESCAPE)
                input.cancel = input.escape = true;
            if ((event.key.keysym.sym == SDLK_BACKSPACE || event.key.keysym.sym == SDLK_b))
                input.back = true;
            if (event.key.keysym.sym == SDLK_SPACE || event.key.keysym.sym == SDLK_RETURN)
                input.confirm = true;
        }
        if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
            input.clicked = true;
            input.mouse_x = event.button.x;
            input.mouse_y = event.button.y;

        }
    }
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    input.up = keys[SDL_SCANCODE_UP];
    input.down = keys[SDL_SCANCODE_DOWN];
    input.left = keys[SDL_SCANCODE_LEFT];
    input.right = keys[SDL_SCANCODE_RIGHT];
    joycon_poll(&input);
    return input;
}
