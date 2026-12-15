#include "player.h"

void player_init(Player *player, int id) {
    *player = (Player){.id = id, .hp = 100, .max_hp = 100,
                       .attack = 5, .level = 1, .coins = 50, .job_id = JOB_UNSET};
}
