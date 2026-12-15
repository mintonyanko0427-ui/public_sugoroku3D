#include "tile.h"
#include <limits.h>
#include <stdlib.h>

void tile_apply(Player *player, TileType type) {
    if (type == TILE_BLUE) {
        int gain = 2 + rand() % 3;
        player->coins = player->coins > INT_MAX - gain ? INT_MAX : player->coins + gain;
    } else if (type == TILE_RED) {
        int damage = 1 + rand() % 3;
        int loss = 1 + rand() % 2;
        player->hp = player->hp > damage ? player->hp - damage : 0;
        player->coins = player->coins > loss ? player->coins - loss : 0;
    } else if (type == TILE_GREEN) {
        int recovery = player->max_hp - player->hp;
        player->hp += recovery < 20 ? recovery : 20;
    }
}
