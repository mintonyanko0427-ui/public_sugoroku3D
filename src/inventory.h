#ifndef SUGOROKU_INVENTORY_H
#define SUGOROKU_INVENTORY_H
#include "game_types.h"
typedef struct {
    const char *name, *effect;
    int price;
} ShopProduct;

extern const ShopProduct shop_products[SHOP_ITEM_COUNT];
bool inventory_can_buy(const Player *player,ShopItem item);
bool inventory_can_use(const Player *player,ShopItem item,bool item_used);
int inventory_count(const Player *player);
ShopItem inventory_slot(const Player *player,int slot);
int inventory_shopper(const GameState *game,int viewer);
bool inventory_action(GameState *game,int seat,ShopAction action,ShopItem item);
#endif
