#include "map.h"
#include "world_tiles.h"

_Static_assert(sizeof world_tiles / sizeof *world_tiles == BOARD_TILE_COUNT,
               "Board size must match the supplied model");

TileType map_landing_type(int position) {
    return world_tiles[position].type;
}

StageType map_area(int position) {
    return world_tiles[position].area;
}

const float *map_tile_position(int position) {
    if(position<0)position=0;
    if(position>=BOARD_TILE_COUNT)position=BOARD_TILE_COUNT-1;
    return world_tiles[position].position;
}

int map_shop_position(void) {
    return BOARD_TILE_COUNT/2-1;
}

bool map_advance(GameMap *map) {
    if(map->vehicle_position<BOARD_TILE_COUNT-1)map->vehicle_position++;
    return map->vehicle_position==BOARD_TILE_COUNT-1;
}
