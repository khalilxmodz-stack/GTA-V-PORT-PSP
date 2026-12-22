#include "game.h"

#include <math.h>
#include <string.h>
#include <pspctrl.h>
#include "game_audio.h"

#define GAME_PI 3.14159265358979323846f
#define GAME_TAU (GAME_PI * 2.0f)
#define GAME_SHOT_RANGE 48.0f
#define GAME_NPC_HIT_RADIUS 0.72f
#define GAME_BULLET_DAMAGE 34.0f

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static float approach(float current, float target, float rate, float dt)
{
    return current + (target - current) * (1.0f - expf(-rate * dt));
}

static float angle_delta(float from, float to)
{
    float d = to - from;
    while (d > GAME_PI) d -= GAME_TAU;
    while (d < -GAME_PI) d += GAME_TAU;
    return d;
}

static float dead_zone(float value)
{
    float magnitude = fabsf(value);
    if (magnitude < 0.18f) return 0.0f;
    magnitude = (magnitude - 0.18f) / 0.82f;
    return value < 0.0f ? -magnitude : magnitude;
}

void gameplay_init(GameState *game)
{
    memset(game, 0, sizeof(*game));
    game->vehicle.x = 4.6f;
    game->vehicle.z = 3.2f;
    game->vehicle.yaw = 0.0f;

    game->npcs[0] = (GameNpc){0.0f, 15.5f, 0.0f, 100.0f, 0.0f, 1};
    game->npcs[1] = (GameNpc){-4.3f, 18.0f, 0.10f, 100.0f, 0.0f, 1};
    game->npcs[2] = (GameNpc){4.2f, 19.0f, -0.10f, 100.0f, 0.0f, 1};
    game->fire_cooldown = 0.0f;
    game->step_timer = 0.15f;
    game->aiming = 0;
    game->kills = 0;
    game->previous_buttons = 0;
    game_audio_init();
}

static void enter_vehicle(GameState *game, Player *player, GameCamera *camera)
{
    game->vehicle.occupied = 1;
    game->vehicle.speed = 0.0f;
    player->x = game->vehicle.x;
    player->z = game->vehicle.z;
    player->y = 0.0f;
    player->vx = player->vy = player->vz = 0.0f;
    player->aiming = 0;
    camera->target_yaw = game->vehicle.yaw;
    camera->target_distance = 8.0f;
    camera->height = 2.5f;
    camera->shoulder_offset = 0.0f;
}

static void exit_vehicle(GameState *game, Player *player, GameCamera *camera)
{
    const float side = 1.55f;
    game->vehicle.occupied = 0;
    player->x = game->vehicle.x + cosf(game->vehicle.yaw) * side;
    player->z = game->vehicle.z - sinf(game->vehicle.yaw) * side;
    player->y = 0.0f;
    player->vx = player->vy = player->vz = 0.0f;
    player->yaw = game->vehicle.yaw;
    player->grounded = 1;
    player->previous_buttons = 0;
    camera->target_yaw = player->yaw;
    camera->height = 1.78f;
    camera->shoulder_offset = 0.34f;
    camera->target_distance = 4.65f;
}

static void update_vehicle(GameState *game, Player *player,
                           GameCamera *camera, const SceCtrlData *pad, float dt)
{
    GameVehicle *car = &game->vehicle;
    float throttle = dead_zone((128.0f - (float)pad->Ly) / 127.0f);
    float steer = dead_zone((128.0f - (float)pad->Lx) / 127.0f);
    float target_speed = 0.0f;
    float acceleration = 2.6f;
    float speed_delta;
    float target_yaw_rate;
    float reverse_sign;
    int brake = 0;
    int handbrake = 0;

    if (pad->Buttons & PSP_CTRL_UP) throttle = 1.0f;
    if (pad->Buttons & PSP_CTRL_DOWN) throttle = -1.0f;
    if (pad->Buttons & PSP_CTRL_LEFT) steer = 1.0f;
    if (pad->Buttons & PSP_CTRL_RIGHT) steer = -1.0f;

    /* R1 is accelerator. L1 is brake first, then reverse when stopped. */
    if ((pad->Buttons & PSP_CTRL_RTRIGGER) &&
        (pad->Buttons & PSP_CTRL_LTRIGGER)) {
        brake = 1;
        target_speed = 0.0f;
        acceleration = 30.0f;
    } else if (pad->Buttons & PSP_CTRL_RTRIGGER) {
        target_speed = 18.0f;
        if (car->speed < -0.35f) {
            target_speed = 0.0f;
            brake = 1;
        }
        acceleration = 8.8f;
    } else if (pad->Buttons & PSP_CTRL_LTRIGGER) {
        if (fabsf(car->speed) > 0.45f) {
            target_speed = 0.0f;
            brake = 1;
            acceleration = 22.0f;
        } else {
            target_speed = -6.0f;
            acceleration = 6.2f;
        }
    } else if (throttle > 0.035f) {
        target_speed = throttle * 18.0f;
        if (car->speed < -0.35f) {
            target_speed = 0.0f;
            brake = 1;
        }
        acceleration = 8.2f;
    } else if (throttle < -0.035f) {
        if (car->speed > 0.45f) {
            target_speed = 0.0f;
            brake = 1;
            acceleration = 19.0f;
        } else {
            target_speed = throttle * 6.0f;
            acceleration = 5.8f;
        }
    }

    if (pad->Buttons & PSP_CTRL_CIRCLE) {
        handbrake = 1;
        brake = 1;
        target_speed = 0.0f;
        acceleration = 28.0f;
    }

    speed_delta = target_speed - car->speed;
    {
        const float max_delta = acceleration * dt;
        if (speed_delta > max_delta) speed_delta = max_delta;
        if (speed_delta < -max_delta) speed_delta = -max_delta;
        car->speed += speed_delta;
    }
    if (fabsf(car->speed) < 0.025f && fabsf(target_speed) < 0.025f)
        car->speed = 0.0f;

    car->steering = approach(car->steering, steer, 9.0f, dt);
    reverse_sign = car->speed >= 0.0f ? 1.0f : -1.0f;
    target_yaw_rate = car->steering *
                      (0.20f + 0.82f * clampf(fabsf(car->speed) / 18.0f, 0.0f, 1.0f)) *
                      reverse_sign;
    if (handbrake) target_yaw_rate *= 1.28f;
    car->yaw_rate = approach(car->yaw_rate, target_yaw_rate,
                             handbrake ? 4.5f : 8.5f, dt);
    car->yaw += car->yaw_rate * dt;

    /* Small lateral slip makes fast turns feel less like a pivoting box. */
    car->lateral_speed += car->steering * fabsf(car->speed) *
                          (handbrake ? 0.48f : 0.15f) * dt;
    car->lateral_speed = clampf(car->lateral_speed, -3.0f, 3.0f);
    car->lateral_speed *= expf(-(handbrake ? 1.9f : (brake ? 4.5f : 6.8f)) * dt);

    {
        const float forward_x = sinf(car->yaw);
        const float forward_z = cosf(car->yaw);
        const float right_x = cosf(car->yaw);
        const float right_z = -sinf(car->yaw);
        car->x += (forward_x * car->speed + right_x * car->lateral_speed) * dt;
        car->z += (forward_z * car->speed + right_z * car->lateral_speed) * dt;
    }

    player->x = car->x;
    player->z = car->z;
    player->y = 0.0f;
    player->yaw = car->yaw;
    player->vx = sinf(car->yaw) * car->speed;
    player->vz = cosf(car->yaw) * car->speed;
    player->grounded = 1;
    player->gait_phase += fabsf(car->speed) * dt;
    player->animation_time += dt;

    camera->target_yaw = car->yaw;
    camera->target_distance = 8.4f + clampf(fabsf(car->speed) * 0.10f, 0.0f, 2.0f);
    camera->target_pitch = 0.11f;
    camera->yaw += angle_delta(camera->yaw, camera->target_yaw) *
                   (1.0f - expf(-5.5f * dt));
    camera->pitch = approach(camera->pitch, camera->target_pitch, 4.5f, dt);
    camera->distance = approach(camera->distance, camera->target_distance, 3.8f, dt);
    {
        const float sy = sinf(camera->yaw);
        const float cy = cosf(camera->yaw);
        const float ex = car->x + sy * camera->distance;
        const float ey = 2.45f + sinf(camera->pitch) * camera->distance;
        const float ez = car->z - cy * camera->distance;
        camera->position_x = approach(camera->position_x, ex, 7.5f, dt);
        camera->position_y = approach(camera->position_y, ey, 7.0f, dt);
        camera->position_z = approach(camera->position_z, ez, 7.5f, dt);
        camera->initialized = 1;
    }
}
static void update_shooting(GameState *game, const Player *player,
                            const GameCamera *camera, const SceCtrlData *pad,
                            float dt)
{
    float dir_x, dir_y, dir_z;
    float origin_x, origin_y, origin_z;
    float best_t = GAME_SHOT_RANGE + 1.0f;
    int hit = -1;
    int i;

    game->fire_cooldown = fmaxf(0.0f, game->fire_cooldown - dt);
    game->muzzle_flash_time = fmaxf(0.0f, game->muzzle_flash_time - dt);
    if (!game->aiming || !(pad->Buttons & PSP_CTRL_RTRIGGER) ||
        game->fire_cooldown > 0.0f)
        return;

    game->fire_cooldown = 0.115f;
    game->muzzle_flash_time = 0.055f;
    game_audio_play_gun();

    origin_x = camera->position_x;
    origin_y = camera->position_y;
    origin_z = camera->position_z;
    /* Match the exact camera look target so the reticle and hit ray agree. */
    dir_x = player->x + sinf(player->yaw) * 0.10f - origin_x;
    dir_y = player->y + 1.02f - origin_y;
    dir_z = player->z + cosf(player->yaw) * 0.10f - origin_z;
    {
        const float direction_length = sqrtf(dir_x * dir_x +
                                             dir_y * dir_y +
                                             dir_z * dir_z);
        if (direction_length > 0.001f) {
            dir_x /= direction_length;
            dir_y /= direction_length;
            dir_z /= direction_length;
        }
    }

    for (i = 0; i < GAME_NPC_COUNT; ++i) {
        const GameNpc *npc = &game->npcs[i];
        const float dx = npc->x - origin_x;
        const float dy = 0.95f - origin_y;
        const float dz = npc->z - origin_z;
        const float t = dx * dir_x + dy * dir_y + dz * dir_z;
        float px, py, pz, distance_sq;

        if (!npc->alive || t <= 0.0f || t >= best_t || t > GAME_SHOT_RANGE)
            continue;
        px = origin_x + dir_x * t;
        py = origin_y + dir_y * t;
        pz = origin_z + dir_z * t;
        distance_sq = (npc->x - px) * (npc->x - px) +
                      (0.95f - py) * (0.95f - py) +
                      (npc->z - pz) * (npc->z - pz);
        if (distance_sq <= GAME_NPC_HIT_RADIUS * GAME_NPC_HIT_RADIUS) {
            best_t = t;
            hit = i;
        }
    }

    if (hit >= 0) {
        GameNpc *npc = &game->npcs[hit];
        npc->health -= GAME_BULLET_DAMAGE;
        if (npc->health <= 0.0f) {
            npc->health = 0.0f;
            npc->alive = 0;
            npc->death_time = 0.0f;
            ++game->kills;
        }
    }
}

void gameplay_update(GameState *game, Player *player, GameCamera *camera,
                     const SceCtrlData *pad, float dt)
{
    const unsigned int pressed = pad->Buttons & ~game->previous_buttons;
    float speed;

    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.05f) dt = 0.05f;

    if (pressed & PSP_CTRL_TRIANGLE) {
        if (game->vehicle.occupied) {
            exit_vehicle(game, player, camera);
        } else {
            const float dx = player->x - game->vehicle.x;
            const float dz = player->z - game->vehicle.z;
            if (dx * dx + dz * dz <= 2.75f * 2.75f)
                enter_vehicle(game, player, camera);
        }
    }

    if (game->vehicle.occupied) {
        game->aiming = 0;
        player->aiming = 0;
        update_vehicle(game, player, camera, pad, dt);
        player->previous_buttons = pad->Buttons;
    } else {
        game->aiming = (pad->Buttons & PSP_CTRL_LTRIGGER) != 0;
        player->aiming = game->aiming;
        player_update(player, camera, pad, dt);

        speed = sqrtf(player->vx * player->vx + player->vz * player->vz);
        if (player->grounded && speed > 0.65f) {
            game->step_timer -= dt;
            if (game->step_timer <= 0.0f) {
                game_audio_play_footstep();
                game->step_timer = player->movement_state == PLAYER_STATE_SPRINT ? 0.28f :
                                   (player->movement_state == PLAYER_STATE_RUN ? 0.34f : 0.46f);
            }
        } else {
            game->step_timer = 0.08f;
        }
        update_shooting(game, player, camera, pad, dt);
    }

    {
        int i;
        for (i = 0; i < GAME_NPC_COUNT; ++i)
            if (!game->npcs[i].alive)
                game->npcs[i].death_time += dt;
    }
    game->previous_buttons = pad->Buttons;
}
