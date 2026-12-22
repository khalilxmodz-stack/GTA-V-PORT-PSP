#include "game.h"

#include <math.h>
#include <string.h>
#include <pspctrl.h>
#include "game_audio.h"

#define GAME_PI 3.14159265358979323846f
#define GAME_TAU (GAME_PI * 2.0f)
#define GAME_GRAVITY 9.81f
#define GAME_WHEELBASE 3.53f
#define GAME_TRACK_WIDTH 1.62f
#define GAME_WHEEL_RADIUS 0.4241f
#define GAME_SUSPENSION_TRAVEL 0.19f
#define GAME_SPRING_STIFFNESS 62.0f
#define GAME_SPRING_DAMPING 13.5f
#define GAME_ENTER_SECONDS 0.88f
#define GAME_CAR_HALF_WIDTH 1.06f
#define GAME_CAR_HALF_LENGTH 2.72f

/* Derived from the four wheel-node pivots in models/albany_alpha.glb,
   normalized to the same 0.0028 world scale as the rendered vehicle. */
static const float wheel_local[GAME_WHEEL_COUNT][3] = {
    { 0.801172f, 0.424071f, -1.714246f},
    { 0.801172f, 0.424071f,  1.818507f},
    {-0.817834f, 0.424071f, -1.714246f},
    {-0.817834f, 0.424071f,  1.818507f}
};

static float clampf(float value, float low, float high)
{
    return value < low ? low : (value > high ? high : value);
}

static float approach(float current, float target, float rate, float dt)
{
    return current + (target - current) * (1.0f - expf(-rate * dt));
}

static float angle_delta(float from, float to)
{
    float delta = to - from;
    while (delta > GAME_PI) delta -= GAME_TAU;
    while (delta < -GAME_PI) delta += GAME_TAU;
    return delta;
}

static float dead_zone(float value)
{
    float magnitude = fabsf(value);
    if (magnitude < 0.16f) return 0.0f;
    magnitude = (magnitude - 0.16f) / 0.84f;
    return value < 0.0f ? -magnitude : magnitude;
}

static float smoothstep(float value)
{
    value = clampf(value, 0.0f, 1.0f);
    return value * value * (3.0f - 2.0f * value);
}

static float ramp_height_at(const GameRamp *ramp, float x, float z)
{
    const float dx = x - ramp->x;
    const float dz = z - ramp->z;
    const float cosine = cosf(ramp->yaw);
    const float sine = sinf(ramp->yaw);
    const float local_x = cosine * dx - sine * dz;
    const float local_z = sine * dx + cosine * dz;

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

static void wheel_world_position(const GameVehicle *car, int wheel_index,
                                 float *x, float *z)
{
    const float cosine = cosf(car->yaw);
    const float sine = sinf(car->yaw);
    const float local_x = wheel_local[wheel_index][0];
    const float local_z = wheel_local[wheel_index][2];
    *x = car->x + cosine * local_x + sine * local_z;
    *z = car->z - sine * local_x + cosine * local_z;
}

static void sample_wheel_ground(const GameState *game, const GameVehicle *car,
                                float heights[GAME_WHEEL_COUNT],
                                float *average, float *front, float *rear,
                                float *left, float *right)
{
    float sum = 0.0f;
    int i;
    for (i = 0; i < GAME_WHEEL_COUNT; ++i) {
        float x, z;
        wheel_world_position(car, i, &x, &z);
        heights[i] = terrain_height_at(game, x, z);
        sum += heights[i];
    }
    *average = sum * 0.25f;
    *rear = (heights[0] + heights[2]) * 0.5f;
    *front = (heights[1] + heights[3]) * 0.5f;
    *right = (heights[0] + heights[1]) * 0.5f;
    *left = (heights[2] + heights[3]) * 0.5f;
}

static void resolve_barrier_collision(GameState *game)
{
    GameVehicle *car = &game->vehicle;
    const float cosine = cosf(car->yaw);
    const float sine = sinf(car->yaw);
    const float forward_x = sine;
    const float forward_z = cosine;
    const float right_x = cosine;
    const float right_z = -sine;
    float velocity_x = forward_x * car->speed + right_x * car->lateral_speed;
    float velocity_z = forward_z * car->speed + right_z * car->lateral_speed;
    int i;

    for (i = 0; i < GAME_BARRIER_COUNT; ++i) {
        const GameBarrier *barrier = &game->barriers[i];
        const float dx = car->x - barrier->x;
        const float dz = car->z - barrier->z;
        const float bc = cosf(barrier->yaw);
        const float bs = sinf(barrier->yaw);
        const float local_x = bc * dx - bs * dz;
        const float local_z = bs * dx + bc * dz;
        const float extent_x = barrier->half_width + GAME_CAR_HALF_WIDTH;
        const float extent_z = barrier->half_length + GAME_CAR_HALF_LENGTH;
        float penetration_x, penetration_z;
        float normal_x, normal_z;
        float into_wall;

        if (car->y > barrier->height + 0.85f)
            continue;
        if (fabsf(local_x) >= extent_x || fabsf(local_z) >= extent_z)
            continue;

        penetration_x = extent_x - fabsf(local_x);
        penetration_z = extent_z - fabsf(local_z);
        if (penetration_x < penetration_z) {
            const float sign = local_x >= 0.0f ? 1.0f : -1.0f;
            normal_x = bc * sign;
            normal_z = -bs * sign;
            car->x += normal_x * (penetration_x + 0.035f);
            car->z += normal_z * (penetration_x + 0.035f);
        } else {
            const float sign = local_z >= 0.0f ? 1.0f : -1.0f;
            normal_x = bs * sign;
            normal_z = bc * sign;
            car->x += normal_x * (penetration_z + 0.035f);
            car->z += normal_z * (penetration_z + 0.035f);
        }

        into_wall = velocity_x * normal_x + velocity_z * normal_z;
        if (into_wall < 0.0f) {
            velocity_x -= 1.42f * into_wall * normal_x;
            velocity_z -= 1.42f * into_wall * normal_z;
            velocity_x *= 0.70f;
            velocity_z *= 0.70f;
            car->speed = velocity_x * forward_x + velocity_z * forward_z;
            car->lateral_speed = velocity_x * right_x + velocity_z * right_z;
            car->yaw_rate += (normal_x * forward_z - normal_z * forward_x) * 0.20f;
        }
        car->camera_shake = fmaxf(car->camera_shake, 0.76f);
        car->suspension_compression = fmaxf(car->suspension_compression, 0.18f);
    }
}

static void update_suspension(GameVehicle *car,
                              const float heights[GAME_WHEEL_COUNT],
                              float average_height, float dt)
{
    int i;
    for (i = 0; i < GAME_WHEEL_COUNT; ++i) {
        GameWheel *wheel = &car->wheels[i];
        const float local_x = wheel_local[i][0];
        const float local_z = wheel_local[i][2];
        const float pitch_offset = sinf(car->pitch) * local_z;
        const float roll_offset = -sinf(car->roll) * local_x;
        float target;

        if (car->grounded) {
            target = heights[i] - average_height - pitch_offset - roll_offset;
            target = clampf(target, -GAME_SUSPENSION_TRAVEL, GAME_SUSPENSION_TRAVEL);
            wheel->touching = heights[i] <= average_height + 0.42f;
        } else {
            target = 0.0f;
            wheel->touching = 0;
        }

        {
            const float spring_force = (target - wheel->suspension) *
                                       GAME_SPRING_STIFFNESS -
                                       wheel->suspension_velocity *
                                       GAME_SPRING_DAMPING;
            wheel->suspension_velocity += spring_force * dt;
            wheel->suspension += wheel->suspension_velocity * dt;
            if (wheel->suspension > GAME_SUSPENSION_TRAVEL) {
                wheel->suspension = GAME_SUSPENSION_TRAVEL;
                if (wheel->suspension_velocity > 0.0f)
                    wheel->suspension_velocity = 0.0f;
            } else if (wheel->suspension < -GAME_SUSPENSION_TRAVEL) {
                wheel->suspension = -GAME_SUSPENSION_TRAVEL;
                if (wheel->suspension_velocity < 0.0f)
                    wheel->suspension_velocity = 0.0f;
            }
        }
        wheel->contact_height = heights[i];
    }
}

static void update_vehicle_camera(const GameVehicle *car, GameCamera *camera,
                                  float dt)
{
    const float speed = fabsf(car->speed);
    const float distance = 8.4f + clampf(speed * 0.15f, 0.0f, 4.8f);
    const float shake = car->camera_shake;
    const float desired_height = car->y + 2.75f +
                                 clampf(speed * 0.030f, 0.0f, 0.95f) +
                                 sinf(car->camera_time * 34.0f) * shake * 0.075f;
    const float desired_yaw = car->yaw - sinf(car->camera_time * 27.0f) *
                              shake * 0.012f;
    const float sy = sinf(camera->yaw);
    const float cy = cosf(camera->yaw);
    const float ex = car->x + sy * distance +
                     cosf(camera->yaw) * sinf(car->camera_time * 41.0f) *
                     shake * 0.035f;
    const float ey = desired_height + sinf(camera->pitch) * distance;
    const float ez = car->z - cy * distance;

    camera->target_yaw = desired_yaw;
    camera->target_pitch = 0.12f +
                           clampf(speed * 0.0022f, 0.0f, 0.08f) +
                           clampf(car->vertical_speed * 0.010f, -0.10f, 0.10f);
    camera->target_distance = distance;
    camera->yaw += angle_delta(camera->yaw, camera->target_yaw) *
                   (1.0f - expf(-5.4f * dt));
    camera->pitch = approach(camera->pitch, camera->target_pitch, 3.8f, dt);
    camera->distance = approach(camera->distance, distance, 3.0f, dt);
    camera->position_x = approach(camera->position_x, ex, 6.8f, dt);
    camera->position_y = approach(camera->position_y, ey, 6.3f, dt);
    camera->position_z = approach(camera->position_z, ez, 6.8f, dt);
    camera->initialized = 1;
}

void gameplay_init(GameState *game)
{
    memset(game, 0, sizeof(*game));
    game->vehicle.x = 4.6f;
    game->vehicle.z = 3.2f;
    game->vehicle.y = 0.0f;
    game->vehicle.yaw = 0.0f;
    game->vehicle.grounded = 1;

    game->ramps[0] = (GameRamp){4.6f, 17.0f, 0.0f, 17.0f, 6.4f, 3.6f};
    game->ramps[1] = (GameRamp){-6.5f, 13.5f, 0.0f, 8.0f, 3.6f, 1.35f};
    game->ramps[2] = (GameRamp){15.0f, 24.0f, 0.0f, 12.0f, 4.6f, 2.4f};

    /* Physical concrete barriers are placed around the ramp test lane. */
    game->barriers[0] = (GameBarrier){0.48f, 23.0f, 0.0f, 0.25f, 5.8f, 0.70f};
    game->barriers[1] = (GameBarrier){8.72f, 23.0f, 0.0f, 0.25f, 5.8f, 0.70f};
    game->barriers[2] = (GameBarrier){4.6f, 38.2f, 0.0f, 4.1f, 0.30f, 0.72f};

    game->fire_cooldown = 0.0f;
    game->step_timer = 0.15f;
    game_audio_init();
}

static void update_vehicle(GameState *game, Player *player,
                           GameCamera *camera, const SceCtrlData *pad, float dt)
{
    GameVehicle *car = &game->vehicle;
    float throttle = dead_zone((128.0f - (float)pad->Ly) / 127.0f);
    float steer = dead_zone((128.0f - (float)pad->Lx) / 127.0f);
    float wheel_heights[GAME_WHEEL_COUNT];
    float average_height, front_height, rear_height, left_height, right_height;
    float slope_angle, engine_acceleration, drag, speed_ratio;
    float front_steer, target_yaw_rate, grip, lateral_acceleration;
    float speed_before, vertical_before;
    int braking = 0;
    int handbrake = 0;
    int i;

    if (pad->Buttons & PSP_CTRL_UP) throttle = 1.0f;
    if (pad->Buttons & PSP_CTRL_DOWN) throttle = -1.0f;
    if (pad->Buttons & PSP_CTRL_LEFT) steer = 1.0f;
    if (pad->Buttons & PSP_CTRL_RIGHT) steer = -1.0f;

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
            throttle = -0.70f;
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
    sample_wheel_ground(game, car, wheel_heights, &average_height,
                        &front_height, &rear_height, &left_height, &right_height);
    slope_angle = atan2f(front_height - rear_height, GAME_WHEELBASE);

    engine_acceleration = throttle >= 0.0f ? 13.2f : 8.0f;
    engine_acceleration *= 1.0f - 0.34f *
                           clampf(fabsf(car->speed) / 34.0f, 0.0f, 1.0f);
    car->speed += (throttle * engine_acceleration -
                   GAME_GRAVITY * sinf(slope_angle)) * dt;
    drag = 0.13f * car->speed +
           0.0058f * car->speed * fabsf(car->speed);
    car->speed -= drag * dt;

    if (braking)
        car->speed = approach(car->speed, 0.0f,
                              handbrake ? 23.0f : 19.5f, dt);
    car->speed = clampf(car->speed, -9.0f, 32.0f);
    if (fabsf(car->speed) < 0.025f) car->speed = 0.0f;

    /* A steering rack that progressively reduces lock as speed rises. */
    car->steering = approach(car->steering, steer, 8.5f, dt);
    speed_ratio = clampf(fabsf(car->speed) / 32.0f, 0.0f, 1.0f);
    front_steer = car->steering * 0.56f * (1.0f - 0.58f * speed_ratio);
    target_yaw_rate = (car->speed / GAME_WHEELBASE) * tanf(front_steer);
    if (handbrake) target_yaw_rate *= 1.18f;
    car->yaw_rate = approach(car->yaw_rate,
                             clampf(target_yaw_rate, -1.20f, 1.20f),
                             handbrake ? 4.0f : 7.5f, dt);
    car->yaw += car->yaw_rate * dt;

    /* Tire lateral force fades during a handbrake slide; braking adds grip. */
    grip = handbrake ? 1.15f : (braking ? 11.5f : 7.2f);
    lateral_acceleration = -grip * car->lateral_speed -
                           car->speed * car->yaw_rate * 0.72f;
    car->lateral_speed += lateral_acceleration * dt;
    car->lateral_speed = clampf(car->lateral_speed, -10.0f, 10.0f);

    {
        const float fx = sinf(car->yaw);
        const float fz = cosf(car->yaw);
        const float rx = cosf(car->yaw);
        const float rz = -sinf(car->yaw);
        car->x += (fx * car->speed + rx * car->lateral_speed) * dt;
        car->z += (fz * car->speed + rz * car->lateral_speed) * dt;
    }

    resolve_barrier_collision(game);

    sample_wheel_ground(game, car, wheel_heights, &average_height,
                        &front_height, &rear_height, &left_height, &right_height);

    if (car->grounded && average_height < car->y - 0.13f) {
        /* The previous body pitch stores the launch ramp angle at the lip. */
        const float launch_angle = fmaxf(car->pitch, 0.12f);
        car->grounded = 0;
        car->vertical_speed = fmaxf(car->vertical_speed,
                                    fmaxf(speed_before, 0.0f) *
                                    sinf(launch_angle) * 0.82f);
        car->camera_shake = fmaxf(car->camera_shake, 0.16f);
    }

    if (car->grounded) {
        car->y = approach(car->y, average_height, 26.0f, dt);
        car->vertical_speed = 0.0f;
        car->pitch = approach(car->pitch,
                              atan2f(front_height - rear_height, GAME_WHEELBASE),
                              11.0f, dt);
        car->roll = approach(car->roll,
                             atan2f(left_height - right_height, GAME_TRACK_WIDTH) -
                             car->lateral_speed * 0.012f,
                             9.5f, dt);
        car->pitch_velocity = 0.0f;
        car->roll_velocity = 0.0f;
    } else {
        vertical_before = car->vertical_speed;
        car->vertical_speed -= GAME_GRAVITY * dt;
        car->y += car->vertical_speed * dt;

        /* In-air pitch/roll control: throttle lifts the nose, braking lowers it. */
        car->pitch_velocity += (throttle * 0.82f -
                                (braking ? 0.72f : 0.0f) -
                                car->pitch * 1.65f) * dt;
        car->roll_velocity += (steer * 0.65f - car->roll * 1.55f) * dt;
        car->pitch_velocity *= expf(-1.4f * dt);
        car->roll_velocity *= expf(-1.6f * dt);
        car->pitch = clampf(car->pitch + car->pitch_velocity * dt, -0.48f, 0.56f);
        car->roll = clampf(car->roll + car->roll_velocity * dt, -0.42f, 0.42f);

        if (car->y <= average_height && car->vertical_speed <= 0.0f) {
            const float impact = fabsf(vertical_before);
            car->y = average_height;
            car->vertical_speed = 0.0f;
            car->grounded = 1;
            car->pitch_velocity = -car->pitch * 3.0f;
            car->roll_velocity = -car->roll * 2.4f;
            car->suspension_compression = clampf(impact * 0.032f, 0.0f, 0.27f);
            car->camera_shake = fmaxf(car->camera_shake,
                                      clampf(impact * 0.055f, 0.15f, 0.90f));
            for (i = 0; i < GAME_WHEEL_COUNT; ++i)
                car->wheels[i].suspension_velocity +=
                    clampf(impact * 0.22f, 0.0f, 4.5f);
        }
    }

    update_suspension(car, wheel_heights, average_height, dt);
    car->suspension_compression = approach(car->suspension_compression,
                                           0.0f, 7.0f, dt);

    for (i = 0; i < GAME_WHEEL_COUNT; ++i) {
        GameWheel *wheel = &car->wheels[i];
        wheel->spin += car->speed * dt / GAME_WHEEL_RADIUS;
        if (wheel->spin > GAME_TAU || wheel->spin < -GAME_TAU)
            wheel->spin = fmodf(wheel->spin, GAME_TAU);
        wheel->steer = (i == 1 || i == 3) ? front_steer : 0.0f;
    }

    car->camera_shake = approach(car->camera_shake, 0.0f, 3.6f, dt);
    if (car->camera_shake < 0.008f) car->camera_shake = 0.0f;
    car->camera_time += dt;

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

    game->aiming = 0;
    game->muzzle_flash_time = 0.0f;
    game->transition_state = 1;
    game->transition_timer = 0.0f;
    game->transition_from_x = player->x;
    game->transition_from_z = player->z;
    game->transition_target_x = car->x + right_x * 0.70f;
    game->transition_target_z = car->z + right_z * 0.70f;
    game->transition_from_yaw = player->yaw;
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

    camera->target_yaw = game->vehicle.yaw;
    camera->target_distance = game->transition_state == 1 ? 6.2f : 4.65f;
    camera->yaw += angle_delta(camera->yaw, camera->target_yaw) *
                   (1.0f - expf(-5.5f * dt));
    camera->distance = approach(camera->distance, camera->target_distance, 4.0f, dt);
    camera->position_x = approach(camera->position_x,
                                  player->x + sinf(camera->yaw) * camera->distance,
                                  6.0f, dt);
    camera->position_y = approach(camera->position_y, player->y + 2.5f, 6.0f, dt);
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
