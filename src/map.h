#ifndef SUGOROKU_MAP_H
#define SUGOROKU_MAP_H
#include "game_types.h"
bool map_advance(GameMap *map);
TileType map_landing_type(int position);
StageType map_area(int position);
const float *map_tile_position(int position);
int map_shop_position(void);
#endif
