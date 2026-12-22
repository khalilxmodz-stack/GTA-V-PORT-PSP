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
    camera->yaw = 0.0f;
    camera->distance = 4.8f;
    camera->height = 2.15f;
}
void player_update(Player *player, GameCamera *camera, const SceCtrlData *pad, float dt)
{
    float side = apply_dead_zone(((float)pad->Lx - 128.0f) / 127.0f);
    float forward = apply_dead_zone((128.0f - (float)pad->Ly) / 127.0f);
    float move_x, move_z, input_length;
    float target_speed, target_vx, target_vz, acceleration;
    float horizontal_speed;
    unsigned int pressed;
    if (dt <= 0.0f) return;
    dt = clampf(dt, 0.0f, 0.05f);
    pressed = pad->Buttons & ~player->previous_buttons;
    if (pad->Buttons & PSP_CTRL_LEFT) side = -1.0f;
    if (pad->Buttons & PSP_CTRL_RIGHT) side = 1.0f;
    if (pad->Buttons & PSP_CTRL_UP) forward = 1.0f;
    if (pad->Buttons & PSP_CTRL_DOWN) forward = -1.0f;
    if (pad->Buttons & PSP_CTRL_LTRIGGER) camera->yaw += 1.65f * dt;
    if (pad->Buttons & PSP_CTRL_RTRIGGER) camera->yaw -= 1.65f * dt;
    if (pressed & PSP_CTRL_TRIANGLE) {
        player->x = player->y = player->z = 0.0f;
        player->vx = player->vy = player->vz = 0.0f;
        player->yaw = 0.0f;
        player->grounded = 1;
    }
    input_length = sqrtf(side * side + forward * forward);
    if (input_length > 1.0f) {
        side /= input_length;
        forward /= input_length;
    }
    move_x = side * cosf(camera->yaw) + forward * sinf(camera->yaw);
    move_z = -side * sinf(camera->yaw) + forward * cosf(camera->yaw);
    target_speed = (pad->Buttons & PSP_CTRL_CIRCLE) ? 5.0f : 2.45f;
    target_vx = move_x * target_speed;
    target_vz = move_z * target_speed;
    acceleration = (input_length > 0.01f) ? 10.5f : 8.0f;
    player->vx = approach(player->vx, target_vx, acceleration, dt);
    player->vz = approach(player->vz, target_vz, acceleration, dt);
    if (player->grounded && (pressed & PSP_CTRL_CROSS)) {
        player->vy = 6.5f;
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
        player->yaw += angle_delta(player->yaw, desired_yaw) * (1.0f - expf(-12.0f * dt));
    }
    player->animation_time += dt * ((pad->Buttons & PSP_CTRL_CIRCLE) ? 10.0f : 7.2f);
    if (player->animation_time > GTA_TAU * 100.0f)
        player->animation_time = fmodf(player->animation_time, GTA_TAU);
    if (!player->grounded) player->movement_state = 3;
    else if (horizontal_speed < 0.18f) player->movement_state = 0;
    else if (pad->Buttons & PSP_CTRL_CIRCLE) player->movement_state = 2;
    else player->movement_state = 1;
    player->previous_buttons = pad->Buttons;
}
