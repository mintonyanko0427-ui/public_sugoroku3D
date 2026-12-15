#ifndef SUGOROKU_PROTOCOL_H
#define SUGOROKU_PROTOCOL_H
#include "game_types.h"
#include "mini_session.h"
#include <stddef.h>
enum {
  MSG_MINI_COMMAND = 20,
  MSG_MINI_STATE = 21,
  MSG_ROOM_STATE = 22, MSG_CONNECTION_ERROR = 23,
  MSG_PLAYER_JOB = 24,
  MSG_ROLL_CHOICE = 25,
  MSG_DEFENSE_INPUT = 26,
  MSG_INVENTORY_ACTION = 27,
  MSG_START_JOBS = 28,
  PROTOCOL_VERSION = 20261225,
  STATE_DEFENSE_META = 8,
  STATE_DEFENSE_PAWN = 8,
  DEFENSE_STATE_WORDS = STATE_DEFENSE_META + STATE_DEFENSE_PAWN * MAX_PLAYERS,
  MINI_ELAPSED = 6 + 3 * MAX_PLAYERS,
  MINI_FROM_BOARD,
  MINI_SHARED_OFFSET,
  MINI_HERB_PLAYERS_AT = 4,
  MINI_HERB_ITEMS_AT = MINI_HERB_PLAYERS_AT + 6 * MAX_PLAYERS,
  MINI_HERB_BOOST_AT = MINI_HERB_ITEMS_AT + 6 * HERB_ITEMS,
  MINI_HERB_WORDS = MINI_HERB_BOOST_AT + 3 + MAX_PLAYERS + 2 * HERB_ITEMS,
  MINI_STATE_WORDS = MINI_SHARED_OFFSET + MINI_HERB_WORDS,
  MINI_STATE_BYTES = MINI_STATE_WORDS * 4
};
void protocol_mini_encode(unsigned char *data, const MiniSession *session,
                          int players, int seat);
bool protocol_mini_decode(const unsigned char *data, size_t size,
                          MiniSession *session, int players, int seat);
enum {
  STATE_BOARD_WORDS = 23 + 3 * MAX_PLAYERS + MAX_PLAYERS * BOARD_MAX_DICE,
  STATE_PLAYER_WORDS = 8 + SHOP_ITEM_COUNT,
  STATE_BATTLE_OFFSET = STATE_BOARD_WORDS + STATE_PLAYER_WORDS * MAX_PLAYERS,
  STATE_BATTLE_META_WORDS = 11,
  STATE_DEFENSE_OFFSET = STATE_BATTLE_OFFSET + STATE_BATTLE_META_WORDS + BATTLE_LOG_LENGTH * 3,
  STATE_JOBS_STARTED_BYTE = (STATE_DEFENSE_OFFSET + DEFENSE_STATE_WORDS) * 4,
  STATE_PLAYER_NAMES_BYTE = STATE_JOBS_STARTED_BYTE+1,
  STATE_BYTES = STATE_PLAYER_NAMES_BYTE+MAX_PLAYERS*PLAYER_NAME_BYTES
};
void protocol_state(unsigned char *data, const GameState *game, int revision,
                    int seat, int ready);
bool protocol_apply(const unsigned char *data, size_t size, GameState *game,
                    int *revision, int *seat, int *ready);
#endif
