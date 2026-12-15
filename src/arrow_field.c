#include "arrow_field.h"
#include <math.h>

static float coordinate(float n) {
    return fmaxf(-ARROW_FIELD_LIMIT, fminf(ARROW_FIELD_LIMIT, n));
}

static float random_unit(ArrowField *field) {
    field->rng = field->rng * 1664525u + 1013904223u;
    return (field->rng >> 8) * (1.0f / 16777216.0f);
}

void arrow_field_start(ArrowField *field, int count, uint32_t seed) {
    *field = (ArrowField){.count = count < 1 ? 1 : count > MAX_PLAYERS ? MAX_PLAYERS : count,
                          .rng = seed, .next_wave = 0.65f};
    for (int i = 0; i < field->count; i++) {
        field->players[i].x = (i - (field->count - 1) * .5f) * 1.6f;
        field->players[i].z = -1.4f;
    }
}

int arrow_field_survivors(const ArrowField *field) {
    int survivors = 0;
    for (int i = 0; i < field->count; i++) survivors += !field->players[i].out;
    return survivors;
}

static void spawn_wave(ArrowField *field) {
    /* Start at the old 40-second density and reach the same peak at time up. */
    float progress = (40.0f + 20.0f * field->elapsed / ARROW_DURATION) / 60.0f;
    float flight = 1.85f - 1.03f * progress;
    int amount = 2 + (int)(14 * progress * progress);
    int next_seat = 0;
    int first_id = field->spawned;
    for (int i = 0; i < ARROW_SLOTS && amount > 0; i++) {
        ArrowDrop *drop = &field->drops[i];
        if (drop->id) continue;
        float x, z;
        while (next_seat < field->count && field->players[next_seat].out) next_seat++;
        if (progress > .24f && next_seat < field->count) {
            const ArrowPlayer *p = &field->players[next_seat++];
            x = p->x;
            z = p->z;
        } else {
            /* Spread each volley over the field. Keep overlaps between volleys
               so the field becomes harder as their interval decreases. */
            for (int attempt = 0; attempt < 8; attempt++) {
                x = (2 * random_unit(field) - 1) * ARROW_FIELD_LIMIT;
                z = (2 * random_unit(field) - 1) * ARROW_FIELD_LIMIT;
                bool clear = true;
                for (int j = 0; j < i; j++) {
                    const ArrowDrop *other = &field->drops[j];
                    if (other->id <= first_id) continue;
                    float dx = x - other->x, dz = z - other->z;
                    if (dx * dx + dz * dz < 1.1f * 1.1f) { clear = false; break; }
                }
                if (clear) break;
            }
        }
        *drop = (ArrowDrop){.x = x, .z = z, .height = ARROW_START_HEIGHT,
                            .speed = ARROW_START_HEIGHT / flight, .id = ++field->spawned};
        amount--;
    }
    field->next_wave += 2.15f - 1.71f * progress;
}

static void update_players(ArrowField *field, const InputState inputs[MAX_PLAYERS], float dt) {
    for (int i = 0; i < field->count; i++) {
        ArrowPlayer *p = &field->players[i];
        p->moving = false;
        if (p->out) {
            p->knock_age = fminf(ARROW_FLIGHT_OUT, p->knock_age + dt);
        } else if (field->elapsed < ARROW_DURATION) {
            float dx = (float)inputs[i].right - inputs[i].left;
            float dz = (float)inputs[i].up - inputs[i].down;
            float length = hypotf(dx, dz);
            if (length > 0) {
                float x = coordinate(p->x + dx * 4.2f * dt / length);
                float z = coordinate(p->z + dz * 4.2f * dt / length);
                p->moving = x != p->x || z != p->z;
                p->x = x;
                p->z = z;
                p->yaw = atan2f(-dx, -dz);
            }
        }
    }
}

static void step(ArrowField *field, const InputState inputs[MAX_PLAYERS], float dt) {
    update_players(field, inputs, dt);
    if (field->elapsed < ARROW_DURATION && arrow_field_survivors(field) > 0) {
        field->elapsed = fminf(ARROW_DURATION, field->elapsed + dt);
        for (int i = 0; i < field->count; i++) {
            ArrowPlayer *p = &field->players[i];
            if (!p->out) p->score = (int)(field->elapsed * ARROW_SCORE_HZ);
        }
        if (field->elapsed < ARROW_DURATION) {
            for (int i = 0; i < ARROW_SLOTS; i++) {
                ArrowDrop *drop = &field->drops[i];
                if (!drop->id) continue;
                drop->height -= drop->speed * dt;
                if (drop->height > .75f) continue;
                for (int j = 0; j < field->count; j++) {
                    ArrowPlayer *p = &field->players[j];
                    float dx = p->x - drop->x, dz = p->z - drop->z;
                    if (p->out || dx * dx + dz * dz > ARROW_HIT_RADIUS * ARROW_HIT_RADIUS) continue;
                    p->out = true;
                    p->moving = false;
                    /* Send the pawn outward from the arena centre. */
                    p->yaw = fabsf(p->x) + fabsf(p->z) > .01f ? atan2f(-p->x, -p->z) : 3.14159265f;
                }
                if (drop->height <= 0) drop->id = 0;
            }
            if (field->elapsed >= field->next_wave && arrow_field_survivors(field) > 0)
                spawn_wave(field);
        }
    }
    if (field->elapsed >= ARROW_DURATION || arrow_field_survivors(field) == 0) {
        for (int i = 0; i < ARROW_SLOTS; i++) field->drops[i].id = 0;
        for (int i = 0; i < field->count; i++)
            if (field->players[i].out && field->players[i].knock_age < ARROW_FLIGHT_OUT) return;
        field->done = true;
    }
}

void arrow_field_update(ArrowField *field, const InputState inputs[MAX_PLAYERS], float dt) {
    if (!isfinite(dt) || dt <= 0) return;
    dt = fminf(dt, .25f);
    while (dt > 0 && !field->done) {
        float part = fminf(dt, .02f);
        step(field, inputs, part);
        dt -= part;
    }
}
