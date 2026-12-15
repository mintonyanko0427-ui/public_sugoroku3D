#ifndef HERB_FIELD_H
#define HERB_FIELD_H
#include "minigame.h"
#define HERB_ITEMS 24
enum { HERB_DURATION=MINI_STANDARD_SECONDS, HERB_DROPS_PER_SECOND=5,
       HERB_MAX_DROPS=HERB_DURATION*HERB_DROPS_PER_SECOND };
#define HERB_BOMB_RADIUS 1.0f
#define HERB_BOMB_WARNING_RADIUS .75f
#define HERB_FALL_HEIGHT 6.0f
#define HERB_FALL_SPEED 3.2f
#define HERB_BOMB_FALL_MS 1875
#define HERB_BOMB_FUSE_MS 2000
#define HERB_BOMB_GRACE_MS 1000
#define HERB_PLAYER_RADIUS .48f
#define HERB_BUFF_SECONDS 5.0f
void resolve_player_contacts(const float before[MAX_PLAYERS],float next[MAX_PLAYERS],
                             const float other[MAX_PLAYERS],int active_mask,float diameter);
/* Bombs retain their identity during the shared grape effect. */
typedef enum { ITEM_APPLE, ITEM_LEAF, ITEM_MIKAN, ITEM_GRAPES, ITEM_KIND_COUNT } HerbItemKind;
typedef struct {float x,z,yaw,invulnerable,speed_boost;int score;bool moving;} HerbPlayer;
typedef struct {float x,z,height,fuse;bool bomb,active;int id;HerbItemKind kind;} FallingItem;
typedef struct {HerbPlayer players[MAX_PLAYERS];FallingItem items[HERB_ITEMS];float elapsed,grape_boost;int count,spawned,mikan_spawned,grapes_spawned;bool done;} HerbField;
HerbItemKind herb_item_kind(const HerbField *field,const FallingItem *item);
void herb_field_start(HerbField *field,int players);
void herb_field_update(HerbField *field,const InputState inputs[MAX_PLAYERS],float dt);
#endif
