#include "player.h"

#include <math.h>
#include <string.h>

#define GTA_PI 3.14159265358979323846f
#define GTA_TAU (GTA_PI * 2.0f)

static float clampf(float value, float low, float high)
{
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

static float apply_dead_zone(float value)
{
    const float dead_zone = 0.18f;
    float magnitude = fabsf(value);
    if (magnitude <= dead_zone) return 0.0f;
    magnitude = (magnitude - dead_zone) / (1.0f - dead_zone);
    return (value < 0.0f) ? -magnitude : magnitude;
}

static float approach(float current, float target, float rate, float dt)
{
    const float blend = 1.0f - expf(-rate * dt);
    return current + (target - current) * blend;
}

static float angle_delta(float from, float to)
{
    float delta = to - from;
    while (delta > GTA_PI) delta -= GTA_TAU;
    while (delta < -GTA_PI) delta += GTA_TAU;
    return delta;
}

void player_init(Player *player)
{
    memset(player, 0, sizeof(*player));
    player->grounded = 1;
}

void camera_init(GameCamera *camera)
{
    memset(camera, 0, sizeof(*camera));
    camera->target_pitch = 0.08f;
    camera->pitch = camera->target_pitch;
    camera->distance = 4.65f;
    camera->target_distance = 4.65f;
    camera->height = 1.78f;
    camera->shoulder_offset = 0.34f;
    camera->fov = 59.0f;
}

static void update_camera(Player *player, GameCamera *camera,
                          const SceCtrlData *pad, float speed, float dt)
{
    const unsigned int buttons = pad->Buttons;
    float desired_x, desired_y, desired_z;
    float sin_yaw, cos_yaw;

    if (buttons & PSP_CTRL_LTRIGGER)
        camera->target_yaw += 1.85f * dt;
    if (buttons & PSP_CTRL_RTRIGGER)
        camera->target_yaw -= 1.85f * dt;

    /* Hold SELECT and use the D-pad to look up or down. */
    if (buttons & PSP_CTRL_SELECT) {
        if (buttons & PSP_CTRL_UP) camera->target_pitch -= 0.65f * dt;
        if (buttons & PSP_CTRL_DOWN) camera->target_pitch += 0.65f * dt;
    } else if (!(buttons & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) && speed > 0.70f) {
        /* Softly recenter behind Trevor while he is moving. */
        camera->target_yaw += angle_delta(camera->target_yaw, player->yaw) *
                              (1.0f - expf(-1.35f * dt));
    }

    camera->target_pitch = clampf(camera->target_pitch, -0.18f, 0.48f);
    camera->target_distance = (buttons & PSP_CTRL_SQUARE) ? 3.25f :
                              ((player->movement_state == 2) ? 5.05f : 4.65f);

    camera->yaw += angle_delta(camera->yaw, camera->target_yaw) *
                   (1.0f - expf(-9.0f * dt));
    camera->pitch = approach(camera->pitch, camera->target_pitch, 5.0f, dt);
    camera->distance = approach(camera->distance, camera->target_distance, 4.0f, dt);
    camera->fov = approach(camera->fov,
                           player->movement_state == 2 ? 63.0f : 59.0f,
                           3.5f, dt);

    sin_yaw = sinf(camera->yaw);
    cos_yaw = cosf(camera->yaw);

    /* GTA-style over-the-shoulder follow camera with a spring-damped position. */
    desired_x = player->x + sin_yaw * camera->distance +
                cos_yaw * camera->shoulder_offset;
    desired_y = player->y + camera->height +
                sinf(camera->pitch) * camera->distance;
    desired_z = player->z - cos_yaw * camera->distance +
                sin_yaw * camera->shoulder_offset;

    if (!camera->initialized) {
        camera->position_x = desired_x;
        camera->position_y = desired_y;
        camera->position_z = desired_z;
        camera->initialized = 1;
    } else {
        camera->position_x = approach(camera->position_x, desired_x, 10.0f, dt);
        camera->position_y = approach(camera->position_y, desired_y, 8.0f, dt);
        camera->position_z = approach(camera->position_z, desired_z, 10.0f, dt);
    }
}

void player_update(Player *player, GameCamera *camera,
                   const SceCtrlData *pad, float dt)
{
    float side = apply_dead_zone(((float)pad->Lx - 128.0f) / 127.0f);
    float forward = apply_dead_zone((128.0f - (float)pad->Ly) / 127.0f);
    float move_x, move_z, input_length;
    float target_speed, target_vx, target_vz, acceleration;
    float horizontal_speed, normalized_speed;
    unsigned int pressed;

    if (dt <= 0.0f) return;
    dt = clampf(dt, 0.0f, 0.05f);
    pressed = pad->Buttons & ~player->previous_buttons;

    if (!(pad->Buttons & PSP_CTRL_SELECT)) {
        if (pad->Buttons & PSP_CTRL_LEFT) side = -1.0f;
        if (pad->Buttons & PSP_CTRL_RIGHT) side = 1.0f;
        if (pad->Buttons & PSP_CTRL_UP) forward = 1.0f;
        if (pad->Buttons & PSP_CTRL_DOWN) forward = -1.0f;
    }

    if (pressed & PSP_CTRL_TRIANGLE) {
        player->x = player->y = player->z = 0.0f;
        player->vx = player->vy = player->vz = 0.0f;
        player->yaw = 0.0f;
        player->grounded = 1;
        camera->target_yaw = 0.0f;
    }

    input_length = sqrtf(side * side + forward * forward);
    if (input_length > 1.0f) {
        side /= input_length;
        forward /= input_length;
    }

    /* Camera-relative movement, like a modern third-person action game. */
    move_x = side * cosf(camera->yaw) + forward * sinf(camera->yaw);
    move_z = -side * sinf(camera->yaw) + forward * cosf(camera->yaw);

    target_speed = (pad->Buttons & PSP_CTRL_CIRCLE) ? 5.0f : 2.45f;
    target_vx = move_x * target_speed;
    target_vz = move_z * target_speed;
    acceleration = (input_length > 0.01f) ? 10.5f : 7.0f;

    player->vx = approach(player->vx, target_vx, acceleration, dt);
    player->vz = approach(player->vz, target_vz, acceleration, dt);

    if (player->grounded && (pressed & PSP_CTRL_CROSS)) {
        player->vy = 6.35f;
        player->grounded = 0;
    }
    if (!player->grounded) player->vy -= 18.0f * dt;

    player->x += player->vx * dt;
    player->y += player->vy * dt;
    player->z += player->vz * dt;

    if (player->y <= 0.0f) {
        player->y = 0.0f;
        player->vy = 0.0f;
        player->grounded = 1;
    }

    horizontal_speed = sqrtf(player->vx * player->vx + player->vz * player->vz);
    if (input_length > 0.08f && horizontal_speed > 0.12f) {
        const float desired_yaw = atan2f(player->vx, player->vz);
        player->yaw += angle_delta(player->yaw, desired_yaw) *
                       (1.0f - expf(-11.0f * dt));
    }

    if (!player->grounded) player->movement_state = 3;
    else if (horizontal_speed < 0.18f) player->movement_state = 0;
    else if (pad->Buttons & PSP_CTRL_CIRCLE) player->movement_state = 2;
    else player->movement_state = 1;

    normalized_speed = clampf(horizontal_speed /
                              ((player->movement_state == 2) ? 5.0f : 2.45f),
                              0.0f, 1.0f);
    player->gait_blend = approach(player->gait_blend,
                                  player->grounded ? normalized_speed : 0.0f,
                                  7.5f, dt);
    player->sprint_blend = approach(player->sprint_blend,
                                    player->movement_state == 2 ? 1.0f : 0.0f,
                                    5.5f, dt);

    if (player->gait_blend > 0.015f) {
        const float cadence = 7.4f + 4.8f * player->sprint_blend;
        player->gait_phase += cadence * player->gait_blend * dt;
        if (player->gait_phase > GTA_TAU * 100.0f)
            player->gait_phase = fmodf(player->gait_phase, GTA_TAU);
    }

    player->animation_time += dt;
    if (player->animation_time > GTA_TAU * 100.0f)
        player->animation_time = fmodf(player->animation_time, GTA_TAU);

    update_camera(player, camera, pad, horizontal_speed, dt);
    player->previous_buttons = pad->Buttons;
}
