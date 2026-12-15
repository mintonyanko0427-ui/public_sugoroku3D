#include "inventory.h"
#include "game.h"
#include "game.h"
#include <limits.h>

const ShopProduct shop_products[SHOP_ITEM_COUNT]={
    [SHOP_POTION]={"回復薬","買うと HP 全回復",30},
    [SHOP_WEAPON]={"装備","買うと ATK +10",45},
    [SHOP_DOUBLE_DICE]={"ダブルサイコロ","次のロールで2個",50},
    [SHOP_TRIPLE_DICE]={"トリプルサイコロ","次のロールで3個",70}
};

static bool valid_item(ShopItem item){return (unsigned)item<SHOP_ITEM_COUNT;}

int inventory_count(const Player *p){
    int count=0;
    for(int i=0;i<SHOP_ITEM_COUNT;i++)count+=p->items[i];
    return count;
}

ShopItem inventory_slot(const Player *p,int slot){
    if(slot>=0)
        for(int i=0;i<SHOP_ITEM_COUNT;i++){
            if(slot<p->items[i])return (ShopItem)i;
            slot-=p->items[i];
        }
    return SHOP_ITEM_COUNT;
}

bool inventory_can_buy(const Player *player,ShopItem item){
    if(!valid_item(item) || player->coins<shop_products[item].price)return false;
    if(item==SHOP_POTION)return player->hp<player->max_hp;
    if(item==SHOP_WEAPON)return !player->weapon_id && player->attack<=INT_MAX-SHOP_EQUIPMENT_BONUS;
    return inventory_count(player)<INVENTORY_SLOTS;
}

bool inventory_can_use(const Player *player,ShopItem item,bool item_used){
    if(!valid_item(item) || player->items[item]<=0 || (item!=SHOP_WEAPON && item_used))return false;
    switch(item){
    case SHOP_POTION:return player->hp<player->max_hp;
    case SHOP_WEAPON:return !player->weapon_id && player->attack<=INT_MAX-SHOP_EQUIPMENT_BONUS;
    case SHOP_DOUBLE_DICE:case SHOP_TRIPLE_DICE:return true;
    default:return false;
    }
}

int inventory_shopper(const GameState *game,int viewer){
    unsigned pending=game->turn.shop_pending;
    if(viewer>=0)return (pending&(1u<<viewer))?viewer:-1;
    for(int seat=0;seat<game_human_count(game);seat++)
        if(pending&(1u<<seat))return seat;
    return -1;
}

bool inventory_action(GameState *game,int seat,ShopAction action,ShopItem item){
    TurnState *turn=&game->turn;
    if(game->game_over || seat<0 || seat>=game->scene.selected_player_count)
        return false;
    Player *player=&game->players[seat];
    if(action==SHOP_LEAVE || action==SHOP_BUY){
        if(turn->phase!=PHASE_SHOP || !(turn->shop_pending&(1u<<seat)))return false;
        if(action==SHOP_LEAVE){turn->shop_pending&=~(1u<<seat);return true;}
        if(!inventory_can_buy(player,item))return false;
        player->coins-=shop_products[item].price;
        if(item==SHOP_POTION)player->hp=player->max_hp;
        else if(item==SHOP_WEAPON){
            player->weapon_id=1;
            player->attack+=SHOP_EQUIPMENT_BONUS;
        }else player->items[item]++;
        return true;
    }
    unsigned bit=1u<<seat;
    if(action!=SHOP_USE || !game_can_roll(game,seat) ||
       !inventory_can_use(player,item,(turn->item_used_mask&bit)!=0))
        return false;
    player->items[item]--;
    if(item!=SHOP_WEAPON)turn->item_used_mask|=bit;
    if(item==SHOP_POTION){
        turn->coin_delta=0;
        turn->hp_delta=player->max_hp-player->hp;
        turn->effect_seat=seat;
        turn->effect_serial++;
        player->hp=player->max_hp;
    }
    else if(item==SHOP_WEAPON){player->weapon_id=1;player->attack+=SHOP_EQUIPMENT_BONUS;}
    else turn->extra_dice[seat]=item==SHOP_DOUBLE_DICE?1:2;
    return true;
}
