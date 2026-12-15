#ifndef SUGOROKU_ONLINE_MENU_H
#define SUGOROKU_ONLINE_MENU_H
#include "mini_render.h"
#include "network.h"
bool online_menu_update(MiniMenu *menu, Network *lan, InputState input,
                        uint32_t now, float dt);
#endif
