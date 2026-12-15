#ifndef SUGOROKU_GAME_TYPES_H
#define SUGOROKU_GAME_TYPES_H
#include <stdbool.h>
#include <stdint.h>
#define MAX_PLAYERS 4
#define BOARD_TILE_COUNT 120
#define STAGE_COUNT 6
#include "defense_types.h"
typedef enum { JOB_UNSET=-1, JOB_HERO, JOB_THIEF, JOB_TANK, JOB_MAGE, JOB_COUNT } JobKind;
typedef enum { SHOP_POTION, SHOP_WEAPON, SHOP_DOUBLE_DICE, SHOP_TRIPLE_DICE, SHOP_ITEM_COUNT } ShopItem;
typedef enum { SHOP_BUY, SHOP_USE, SHOP_LEAVE } ShopAction;
enum { BOARD_MAX_DICE=3, SHOP_EQUIPMENT_BONUS=10, INVENTORY_SLOTS=3,
       BOARD_EFFECT_ALL=MAX_PLAYERS, PLAYER_NAME_LENGTH=8,
       PLAYER_NAME_BYTES=4*PLAYER_NAME_LENGTH+1 };
typedef struct {
    int id;            // プレイヤー番号
    int hp;            // 現在のHP
    int max_hp;        // 最大HP
    int attack;        // 攻撃力
    int defense;       // 防御力
    int level;         // レベル
    int exp;           // 経験値
    int coins;         // 所持コイン
    int weapon_id;     // 装備中の武器ID
    int items[SHOP_ITEM_COUNT];
    JobKind job_id;        // 選択した職業ID
    char name[PLAYER_NAME_BYTES];
    int appearance_id; // 選択した見た目ID（性能差なし）
    bool connected;    // 接続中かどうか
} Player;

typedef enum {
    TILE_PLAIN,     // 簡易版の通常マス
    TILE_BLUE,      // コイン獲得
    TILE_RED,       // コイン減少・HP減少
    TILE_GREEN,     // HP回復
    TILE_EVENT,     // イベント
    TILE_HAPPENING, // ハプニング
    TILE_SHOP,      // マップ画面の案内用
    TILE_MINIGAME,
    TILE_BATTLE,
    TILE_START,
    TILE_GATEKEEPER,
    TILE_GOAL
} TileType;

typedef enum {
    STAGE_STARTING_TOWN,   // はじまりのまち：約20マス
    STAGE_FIRST_GRASSLAND, // さいしょのそうげん：約40マス
    STAGE_DESERT,          // からからさばく：約30マス
    STAGE_JUNGLE,          // ふんぐらじゃんぐる：約30マス
    STAGE_LAVA,            // ぐらぐらようがん：約30マス
    STAGE_DEMON_CASTLE     // 魔王城：ボス戦。マス数は未指定
} StageType;

typedef struct {
    int vehicle_position;  // マップ全体での現在位置（0始まり）
} GameMap;

typedef enum {
    PHASE_ROLL,       // サイコロを振る
    PHASE_MOVE,       // 共有車両の移動
    PHASE_TILE_EVENT, // 到着したマスの効果
    PHASE_MINIGAME,   // ミニゲーム
    PHASE_BOSS,       // ボス戦
    PHASE_RESULT,     // 結果・終了処理
    PHASE_BATTLE,     // マスで発生した戦闘
    PHASE_SHOP
} GamePhase;

typedef struct {
    int turn_number;              // 現在のターン番号
    int order[MAX_PLAYERS];       // ミニゲームの順位で決まる隊列
    int roll_round;              // 同時に振れる一回分の識別子
    int roll_values[MAX_PLAYERS]; // 各プレイヤーの出目
    int roll_faces[MAX_PLAYERS][BOARD_MAX_DICE];
    int extra_dice[MAX_PLAYERS];
    bool has_rolled[MAX_PLAYERS]; // 各プレイヤーが振ったか
    GamePhase phase;              // 現在のゲーム段階
    int steps_left;
    uint32_t last_step_ms;
    unsigned dice_prepared_mask;
    bool dice_pending; // 最後のサイコロが止まるまで移動を待つ
    unsigned shop_pending;
    int minigame_tiles, color_tiles;
    unsigned played_minigames;
    int coin_delta, hp_delta, effect_seat, effect_serial;
    unsigned item_used_mask;
} TurnState;

typedef struct {
    int hp;        // 現在のHP
    int max_hp;    // 最大HP
    int attack;    // 攻撃力
    int defense;   // 防御力
    int phase;     // 攻撃・防御などの現在段階
    bool defeated; // 撃破済みか
} Boss;

enum { BATTLE_LOG_LENGTH = 5 };
typedef enum {
    BATTLE_OFF, BATTLE_INTRO, BATTLE_PLAYER, BATTLE_ENEMY,
    BATTLE_DEFENSE_COUNTDOWN, BATTLE_WON, BATTLE_LOST
} BattlePhase;
typedef enum {
    BATTLE_LOG_START, BATTLE_LOG_ATTACK, BATTLE_LOG_HIT, BATTLE_LOG_DOWN,
    BATTLE_LOG_WIN, BATTLE_LOG_LOSS, BATTLE_LOG_EXP, BATTLE_LOG_COINS,
    BATTLE_LOG_EVADE, BATTLE_LOG_MAGIC, BATTLE_LOG_COVER,
    BATTLE_LOG_COUNT
} BattleLogKind;
typedef enum { ENEMY_SLIME,ENEMY_REAPER,ENEMY_GOLEM,ENEMY_DARK_KING,ENEMY_BLUE_GHOST,ENEMY_KING,ENEMY_COUNT } EnemyKind;

typedef struct { BattleLogKind kind; int seat, amount; } BattleLog;
typedef struct {
    BattlePhase phase;
    bool boss;
    int hp, max_hp, attack, actor;
    int reward_exp, reward_coins;
    EnemyKind enemy;
    DefenseState defense;
    int defense_countdown_ms;
    int log_count, sequence;
    uint32_t last_ms;
    BattleLog log[BATTLE_LOG_LENGTH];
} BattleState;

typedef struct {
    bool active;                // ミニゲームが進行中か
    float time_remaining;       // 残り時間
    int score[MAX_PLAYERS];     // 各プレイヤーのスコア
    int reward[MAX_PLAYERS];    // 各プレイヤーへの報酬（依頼金を含む）
    bool finished[MAX_PLAYERS]; // 各プレイヤーが終了したか
} MinigameState;

typedef enum {
    SCENE_TITLE,        // タイトル画面
    SCENE_OPTIONS,      // オプション画面
    SCENE_PLAYER_COUNT, // 人数選択画面
    SCENE_APPEARANCE,   // 見た目変更画面
    SCENE_OPENING,      // オープニング会話・依頼受諾
    SCENE_MINIGAME,     // ミニゲーム画面
    SCENE_MAP,          // 各エリアのすごろく画面
    SCENE_BOSS,         // 魔王城のボス戦画面
    SCENE_RESULT,       // 最終結果画面
    SCENE_BATTLE        // エリア戦闘画面
} SceneType;

typedef struct {
    SceneType current;           // 現在のシーン
    SceneType previous;          // 必要に応じて戻り先を記録
    int selected_player_count;   // 選択人数（1～4）
    int appearance_player_index; // 見た目を選択中のプレイヤー番号
    int opening_line_index;      // オープニングで表示中のセリフ番号
    bool opening_choice_active;  // はい／いいえの選択中か
    bool quest_accepted;         // 王様の依頼を引き受けたか
} SceneState;

typedef struct {
    float bgm_volume; // BGM音量（例：0.0～1.0）
    float se_volume;  // 効果音音量（例：0.0～1.0）
} AudioSettings;

typedef struct {
    Player players[MAX_PLAYERS]; // 最大4人分のプレイヤー
    GameMap map;
    SceneState scene;            // 現在の画面・シーンの状態
    AudioSettings audio;         // BGM／SEの音量設定
    TurnState turn;              // ターンの状態
    MinigameState minigame;      // ミニゲームの状態
    Boss boss;                   // ボスの状態
    BattleState battle;
    int human_players;           // Zero uses the selected count without CPU seats.
    bool jobs_started;
    bool game_over;              // ゲーム終了済みか
    bool victory;                // 勝利したか
} GameState;

typedef struct {
    int id;            // 武器ID
    const char *name;  // 武器名
    int price;         // 購入価格
    int attack_bonus;  // 攻撃力補正
    int defense_bonus; // 防御力補正
} Weapon;

typedef struct {
    int id;           // 職業ID
    const char *name; // 職業名
    int base_hp;      // 基本HP
    int base_attack;  // 基本攻撃力
    int base_defense; // 基本防御力
} Job;

typedef struct {
    bool open_map, open_items, prepare_dice;
    bool switch_view; // X: local camera preference
    bool clicked;
    bool mouse_moved, erase;
    bool edit_name, enter, escape;
    char text[64];
    int mouse_x, mouse_y; // SDL logical coordinates
    bool back;     // メニューへ戻る操作
    bool joycon_back;
    bool confirm; // 決定操作
    bool timber_swing,parry_swing; // Joy-Conの振り入力
    unsigned defense_gesture; // 一回の方向入力
    bool cancel;  // キャンセル操作
    bool up;      // 上方向
    bool down;    // 下方向
    bool left;    // 左方向
    bool right;   // 右方向
    float gyro_x; // ジャイロX軸
    float gyro_y; // ジャイロY軸
    float gyro_z; // ジャイロZ軸
} InputState;

typedef enum {
    MSG_PLAYER_READY,    // プレイヤー準備完了
    MSG_ROLL_REQUEST,    // サイコロを振る要求
    MSG_ROLL_RESULT,     // サイコロの結果
    MSG_MOVE_RESULT,     // 移動結果
    MSG_TILE_RESULT,     // マス効果の結果
    MSG_MINIGAME_RESULT, // ミニゲーム結果
    MSG_GAME_STATE,      // ゲーム状態の同期
    MSG_DICE_PREPARE,
    MSG_GAME_OVER        // ゲーム終了
} MessageType;

typedef struct {
    MessageType type; // メッセージの種類
    int player_id;    // 送信者のプレイヤーID
    int sequence;     // メッセージの通し番号など
} MessageHeader;

typedef struct {
    bool connected[MAX_PLAYERS]; // 各プレイヤーが接続中か
    bool ready[MAX_PLAYERS];     // 各プレイヤーの準備完了状態
    int host_player_id;          // ホストのプレイヤーID
} NetworkState;
#endif
