#include "game.h"

#include <math.h>
#include <string.h>
#include <pspctrl.h>
#include "game_audio.h"

#define GAME_PI 3.14159265358979323846f
#define GAME_TAU (GAME_PI * 2.0f)
#define GAME_GRAVITY 9.81f
#define GAME_WHEELBASE 2.30f
#define GAME_TRACK_WIDTH 1.52f
#define GAME_ENTER_SECONDS 0.88f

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
    if (magnitude < 0.16f) return 0.0f;
    magnitude = (magnitude - 0.16f) / 0.84f;
    return value < 0.0f ? -magnitude : magnitude;
}

static float smoothstep(float t)
{
    t = clampf(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static float ramp_height_at(const GameRamp *ramp, float x, float z)
{
    const float dx = x - ramp->x;
    const float dz = z - ramp->z;
    const float c = cosf(ramp->yaw);
    const float s = sinf(ramp->yaw);
    const float local_x = c * dx - s * dz;
    const float local_z = s * dx + c * dz;

    if (fabsf(local_x) > ramp->width * 0.5f ||
        local_z < 0.0f || local_z > ramp->length)
        return 0.0f;
    return ramp->height * (local_z / ramp->length);
}

static float terrain_height_at(const GameState *game, float x, float z)
{
    float height = 0.0f;
    int i;
    for (i = 0; i < GAME_RAMP_COUNT; ++i) {
        const float ramp_height = ramp_height_at(&game->ramps[i], x, z);
        if (ramp_height > height) height = ramp_height;
    }
    return height;
}

static void sample_vehicle_ground(const GameState *game, const GameVehicle *car,
                                  float *average, float *front, float *rear,
                                  float *left, float *right)
{
    const float fx = sinf(car->yaw);
    const float fz = cosf(car->yaw);
    const float rx = cosf(car->yaw);
    const float rz = -sinf(car->yaw);
    const float front_x = car->x + fx * (GAME_WHEELBASE * 0.5f);
    const float front_z = car->z + fz * (GAME_WHEELBASE * 0.5f);
    const float rear_x = car->x - fx * (GAME_WHEELBASE * 0.5f);
    const float rear_z = car->z - fz * (GAME_WHEELBASE * 0.5f);
    const float half_track = GAME_TRACK_WIDTH * 0.5f;
    const float fl = terrain_height_at(game, front_x + rx * half_track,
                                      front_z + rz * half_track);
    const float fr = terrain_height_at(game, front_x - rx * half_track,
                                      front_z - rz * half_track);
    const float rl = terrain_height_at(game, rear_x + rx * half_track,
                                      rear_z + rz * half_track);
    const float rr = terrain_height_at(game, rear_x - rx * half_track,
                                      rear_z - rz * half_track);

    *front = (fl + fr) * 0.5f;
    *rear = (rl + rr) * 0.5f;
    *left = (fl + rl) * 0.5f;
    *right = (fr + rr) * 0.5f;
    *average = (fl + fr + rl + rr) * 0.25f;
}

void gameplay_init(GameState *game)
{
    memset(game, 0, sizeof(*game));
    game->vehicle.x = 4.6f;
    game->vehicle.z = 3.2f;
    game->vehicle.y = 0.0f;
    game->vehicle.yaw = 0.0f;
    game->vehicle.grounded = 1;

    /* One large launch ramp, one compact ramp and one medium ramp. */
    game->ramps[0] = (GameRamp){4.6f, 17.0f, 0.0f, 17.0f, 6.4f, 3.6f};
    game->ramps[1] = (GameRamp){-6.5f, 13.5f, 0.0f, 8.0f, 3.6f, 1.35f};
    game->ramps[2] = (GameRamp){15.0f, 24.0f, 0.0f, 12.0f, 4.6f, 2.4f};

    game->fire_cooldown = 0.0f;
    game->step_timer = 0.15f;
    game->transition_timer = 0.0f;
    game->transition_state = 0;
    game->aiming = 0;
    game->previous_buttons = 0;
    game_audio_init();
}

static void update_vehicle_camera(const GameVehicle *car, GameCamera *camera,
                                  float dt)
{
    const float speed = fabsf(car->speed);
    const float distance = 8.2f + clampf(speed * 0.16f, 0.0f, 4.4f);
    const float desired_height = car->y + 2.75f + clampf(speed * 0.035f, 0.0f, 0.9f);
    const float sy = sinf(camera->yaw);
    const float cy = cosf(camera->yaw);
    const float ex = car->x + sy * distance;
    const float ey = desired_height + sinf(camera->pitch) * distance;
    const float ez = car->z - cy * distance;

    camera->target_yaw = car->yaw;
    camera->target_pitch = 0.15f;
    camera->target_distance = distance;
    camera->yaw += angle_delta(camera->yaw, camera->target_yaw) *
                   (1.0f - expf(-5.2f * dt));
    camera->pitch = approach(camera->pitch, camera->target_pitch, 3.8f, dt);
    camera->distance = approach(camera->distance, distance, 3.0f, dt);
    camera->position_x = approach(camera->position_x, ex, 6.8f, dt);
    camera->position_y = approach(camera->position_y, ey, 6.2f, dt);
    camera->position_z = approach(camera->position_z, ez, 6.8f, dt);
    camera->initialized = 1;
}

static void update_vehicle(GameState *game, Player *player,
                           GameCamera *camera, const SceCtrlData *pad, float dt)
{
    GameVehicle *car = &game->vehicle;
    float throttle = dead_zone((128.0f - (float)pad->Ly) / 127.0f);
    float steer = dead_zone((128.0f - (float)pad->Lx) / 127.0f);
    float front_h, rear_h, left_h, right_h, ground_h;
    float grade, engine_acceleration, drag, steering_angle;
    float target_yaw_rate, target_lateral_speed;
    float speed_ratio, speed_before;
    int braking = 0;
    int handbrake = 0;

    if (pad->Buttons & PSP_CTRL_UP) throttle = 1.0f;
    if (pad->Buttons & PSP_CTRL_DOWN) throttle = -1.0f;
    if (pad->Buttons & PSP_CTRL_LEFT) steer = 1.0f;
    if (pad->Buttons & PSP_CTRL_RIGHT) steer = -1.0f;

    /* Shoulder controls: R1 throttle, L1 brake and then reverse. */
    if (pad->Buttons & PSP_CTRL_RTRIGGER) {
        if (pad->Buttons & PSP_CTRL_LTRIGGER) {
            throttle = 0.0f;
            braking = 1;
        } else {
            throttle = 1.0f;
        }
    } else if (pad->Buttons & PSP_CTRL_LTRIGGER) {
        if (car->speed > 0.45f) {
            throttle = 0.0f;
            braking = 1;
        } else {
            throttle = -0.68f;
        }
    } else if (throttle < -0.04f && car->speed > 0.5f) {
        throttle = 0.0f;
        braking = 1;
    }

    if (pad->Buttons & PSP_CTRL_CIRCLE) {
        handbrake = 1;
        braking = 1;
        throttle = 0.0f;
    }

    speed_before = car->speed;
    engine_acceleration = throttle >= 0.0f ? 12.4f : 7.4f;
    engine_acceleration *= 1.0f - 0.38f * clampf(fabsf(car->speed) / 30.0f, 0.0f, 1.0f);

    /* Grade force is sampled from the surface under the front and rear wheels. */
    sample_vehicle_ground(game, car, &ground_h, &front_h, &rear_h, &left_h, &right_h);
    grade = clampf((front_h - rear_h) / GAME_WHEELBASE, -0.75f, 0.75f);

    car->speed += (throttle * engine_acceleration - GAME_GRAVITY * grade) * dt;
    drag = 0.16f * car->speed + 0.0065f * car->speed * fabsf(car->speed);
    car->speed -= drag * dt;

    if (braking) {
        const float brake_rate = handbrake ? 25.0f : 21.5f;
        car->speed = approach(car->speed, 0.0f, brake_rate, dt);
    }
    car->speed = clampf(car->speed, -9.0f, 30.0f);
    if (fabsf(car->speed) < 0.025f) car->speed = 0.0f;

    /* Speed-sensitive steering with a softened steering rack at high speed. */
    car->steering = approach(car->steering, steer, 7.8f, dt);
    speed_ratio = clampf(fabsf(car->speed) / 30.0f, 0.0f, 1.0f);
    steering_angle = 0.57f * (1.0f - 0.56f * speed_ratio);
    target_yaw_rate = (car->speed / 2.72f) *
                      tanf(car->steering * steering_angle);
    target_yaw_rate = clampf(target_yaw_rate, -1.18f, 1.18f);
    if (handbrake) target_yaw_rate *= 1.18f;
    car->yaw_rate = approach(car->yaw_rate, target_yaw_rate,
                             handbrake ? 4.0f : 7.0f, dt);
    car->yaw += car->yaw_rate * dt;

    /* Tire grip resists lateral slip; handbrake deliberately releases the rear. */
    target_lateral_speed = -car->steering * fabsf(car->speed) *
                           (handbrake ? 0.34f : 0.065f);
    car->lateral_speed = approach(car->lateral_speed, target_lateral_speed,
                                  handbrake ? 2.8f : 8.8f, dt);
    car->lateral_speed *= expf(-(braking && !handbrake ? 3.8f : 0.55f) * dt);

    {
        const float forward_x = sinf(car->yaw);
        const float forward_z = cosf(car->yaw);
        const float right_x = cosf(car->yaw);
        const float right_z = -sinf(car->yaw);
        car->x += (forward_x * car->speed + right_x * car->lateral_speed) * dt;
        car->z += (forward_z * car->speed + right_z * car->lateral_speed) * dt;
    }

    /* Four-wheel height sampling produces body pitch and roll on every ramp. */
    sample_vehicle_ground(game, car, &ground_h, &front_h, &rear_h, &left_h, &right_h);
    if (car->grounded && ground_h < car->y - 0.12f) {
        /* Preserve the positive approach slope at the ramp lip. Front wheels
           may already be beyond the edge in the new four-wheel sample. */
        const float ramp_grade = fmaxf(grade, 0.12f);
        car->grounded = 0;
        car->vertical_speed = fmaxf(car->vertical_speed,
                                   fmaxf(speed_before, 0.0f) * ramp_grade * 0.80f);
    }

    if (car->grounded) {
        car->y = approach(car->y, ground_h, 23.0f, dt);
        car->vertical_speed = 0.0f;
        car->pitch = approach(car->pitch,
                              atan2f(front_h - rear_h, GAME_WHEELBASE),
                              10.0f, dt);
        car->roll = approach(car->roll,
                             atan2f(left_h - right_h, GAME_TRACK_WIDTH),
                             9.0f, dt);
    } else {
        const float previous_vertical_speed = car->vertical_speed;
        car->vertical_speed -= GAME_GRAVITY * dt;
        car->y += car->vertical_speed * dt;
        car->pitch = approach(car->pitch,
                              clampf(car->vertical_speed * 0.035f, -0.28f, 0.30f),
                              2.8f, dt);
        car->roll = approach(car->roll, car->steering * 0.055f, 2.5f, dt);
        if (car->y <= ground_h && car->vertical_speed <= 0.0f) {
            const float impact_speed = fabsf(previous_vertical_speed);
            car->y = ground_h;
            car->vertical_speed = 0.0f;
            car->grounded = 1;
            car->suspension_compression = clampf(impact_speed * 0.035f, 0.0f, 0.28f);
            car->pitch *= 0.55f;
            car->roll *= 0.55f;
        }
    }

    car->suspension_compression = approach(car->suspension_compression,
                                           0.0f, 8.0f, dt);

    player->x = car->x;
    player->y = car->y;
    player->z = car->z;
    player->yaw = car->yaw;
    player->vx = sinf(car->yaw) * car->speed;
    player->vz = cosf(car->yaw) * car->speed;
    player->vy = car->vertical_speed;
    player->grounded = car->grounded;
    player->gait_phase += fabsf(car->speed) * dt;
    player->animation_time += dt;

    update_vehicle_camera(car, camera, dt);
}

static void begin_enter_vehicle(GameState *game, Player *player)
{
    const GameVehicle *car = &game->vehicle;
    const float right_x = cosf(car->yaw);
    const float right_z = -sinf(car->yaw);

    game->transition_state = 1;
    game->transition_timer = 0.0f;
    game->transition_from_x = player->x;
    game->transition_from_z = player->z;
    game->transition_target_x = car->x + right_x * 0.70f;
    game->transition_target_z = car->z + right_z * 0.70f;
    game->transition_from_yaw = player->yaw;
    game->aiming = 0;
    game->muzzle_flash_time = 0.0f;
    player->aiming = 0;
    player->vehicle_enter_blend = 0.0f;
    player->vx = player->vy = player->vz = 0.0f;
}

static void begin_exit_vehicle(GameState *game, Player *player)
{
    const GameVehicle *car = &game->vehicle;
    const float right_x = cosf(car->yaw);
    const float right_z = -sinf(car->yaw);

    game->aiming = 0;
    game->vehicle.occupied = 0;
    game->transition_state = 2;
    game->transition_timer = 0.0f;
    game->transition_from_x = car->x + right_x * 0.70f;
    game->transition_from_z = car->z + right_z * 0.70f;
    game->transition_target_x = car->x + right_x * 1.85f;
    game->transition_target_z = car->z + right_z * 1.85f;
    game->transition_from_yaw = car->yaw;
    player->x = game->transition_from_x;
    player->y = car->y;
    player->z = game->transition_from_z;
    player->yaw = car->yaw;
    player->vehicle_enter_blend = 1.0f;
    player->vx = player->vy = player->vz = 0.0f;
    player->grounded = 1;
}

static void update_vehicle_transition(GameState *game, Player *player,
                                      GameCamera *camera, float dt)
{
    float t, blend;
    game->transition_timer += dt;
    t = clampf(game->transition_timer / GAME_ENTER_SECONDS, 0.0f, 1.0f);
    blend = smoothstep(t);

    player->x = game->transition_from_x +
                (game->transition_target_x - game->transition_from_x) * blend;
    player->z = game->transition_from_z +
                (game->transition_target_z - game->transition_from_z) * blend;
    player->yaw = game->transition_from_yaw;
    player->y = game->vehicle.y + sinf(t * GAME_PI) * 0.055f;
    player->animation_time += dt;
    player->gait_blend = approach(player->gait_blend, 0.0f, 10.0f, dt);
    player->vehicle_enter_blend = game->transition_state == 1 ? blend : 1.0f - blend;
    player->aiming = 0;
    player->grounded = 1;

    if (game->transition_state == 1) {
        camera->target_yaw = game->vehicle.yaw;
        camera->target_distance = 6.2f;
    } else {
        camera->target_yaw = player->yaw;
        camera->target_distance = 4.65f;
    }
    camera->yaw += angle_delta(camera->yaw, camera->target_yaw) *
                   (1.0f - expf(-5.5f * dt));
    camera->distance = approach(camera->distance, camera->target_distance, 4.0f, dt);
    camera->position_x = approach(camera->position_x,
                                  player->x + sinf(camera->yaw) * camera->distance,
                                  6.0f, dt);
    camera->position_y = approach(camera->position_y,
                                  player->y + 2.5f, 6.0f, dt);
    camera->position_z = approach(camera->position_z,
                                  player->z - cosf(camera->yaw) * camera->distance,
                                  6.0f, dt);
    camera->initialized = 1;

    if (t >= 1.0f) {
        if (game->transition_state == 1) {
            game->vehicle.occupied = 1;
            player->x = game->vehicle.x;
            player->y = game->vehicle.y;
            player->z = game->vehicle.z;
            player->grounded = game->vehicle.grounded;
        } else {
            player->grounded = 1;
            player->y = terrain_height_at(game, player->x, player->z);
        }
        player->vehicle_enter_blend = 0.0f;
        game->transition_state = 0;
        game->transition_timer = 0.0f;
    }
}

static void update_shooting(GameState *game, Player *player,
                            const SceCtrlData *pad, float dt)
{
    game->fire_cooldown = fmaxf(0.0f, game->fire_cooldown - dt);
    game->muzzle_flash_time = fmaxf(0.0f, game->muzzle_flash_time - dt);
    player->weapon_recoil = approach(player->weapon_recoil, 0.0f, 13.0f, dt);

    if (!game->aiming || !(pad->Buttons & PSP_CTRL_RTRIGGER) ||
        game->fire_cooldown > 0.0f)
        return;

    game->fire_cooldown = 0.115f;
    game->muzzle_flash_time = 0.060f;
    player->weapon_recoil = 1.0f;
    game_audio_play_gun();
}

void gameplay_update(GameState *game, Player *player, GameCamera *camera,
                     const SceCtrlData *pad, float dt)
{
    const unsigned int pressed = pad->Buttons & ~game->previous_buttons;
    float speed;

    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.05f) dt = 0.05f;

    if (game->transition_state != 0) {
        update_vehicle_transition(game, player, camera, dt);
    } else if (pressed & PSP_CTRL_TRIANGLE) {
        if (game->vehicle.occupied) {
            begin_exit_vehicle(game, player);
            update_vehicle_transition(game, player, camera, dt);
        } else {
            const float dx = player->x - game->vehicle.x;
            const float dz = player->z - game->vehicle.z;
            if (dx * dx + dz * dz <= 3.0f * 3.0f) {
                begin_enter_vehicle(game, player);
                update_vehicle_transition(game, player, camera, dt);
            } else {
                player_update(player, camera, pad, dt);
            }
        }
    } else if (game->vehicle.occupied) {
        game->aiming = 0;
        player->aiming = 0;
        update_vehicle(game, player, camera, pad, dt);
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
        update_shooting(game, player, pad, dt);
    }

    if (!game->vehicle.occupied && game->transition_state == 0)
        player->vehicle_enter_blend = 0.0f;
    game->previous_buttons = pad->Buttons;
}
