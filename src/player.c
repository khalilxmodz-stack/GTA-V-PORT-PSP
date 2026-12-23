#include "player.h"

#include <math.h>
#include <string.h>

#define GTA_PI 3.14159265358979323846f
#define GTA_TAU (GTA_PI * 2.0f)
#define GROUND_Y 0.0f
#define CAPSULE_SKIN 0.012f
#define JUMP_BUFFER_SECONDS 0.13f
#define COYOTE_SECONDS 0.10f
#define LANDING_SECONDS 0.22f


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

static float vector_length(float x, float z)
{
    return sqrtf(x * x + z * z);
}

static void apply_ground_friction(Player *player, float friction, float dt)
{
    float speed = vector_length(player->vx, player->vz);
    float new_speed;

    if (speed <= 0.001f) {
        player->vx = 0.0f;
        player->vz = 0.0f;
        return;
    }

    /* Coulomb-like ground friction: a predictable deceleration in metres/sec². */
    new_speed = speed - friction * dt;
    if (new_speed <= 0.025f) {
        player->vx = 0.0f;
        player->vz = 0.0f;
        return;
    }

    new_speed /= speed;
    player->vx *= new_speed;
    player->vz *= new_speed;
}

/*
 * Character support is now intentionally limited to the large, flat
 * ground plane. There are no streamed environment or building colliders.
 */
static int capsule_resolve_world(Player *player)
{
    /* Stable infinite plane: no streamed geometry or sector state. */
    if (player->y <= GROUND_Y) {
        player->y = GROUND_Y;
        if (player->vy < 0.0f) player->vy = 0.0f;
        player->grounded = 1;
        return 1;
    }
    player->grounded = 0;
    return 0;
}

void player_init(Player *player)
{
    memset(player, 0, sizeof(*player));
    player->grounded = 1;
    player->movement_state = PLAYER_STATE_IDLE;
    player->capsule.radius = 0.27f;
    player->capsule.height = 1.82f;
    player->health = 100.0f;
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

    if (player->aiming) {
        if (buttons & PSP_CTRL_LEFT) camera->target_yaw += 1.55f * dt;
        if (buttons & PSP_CTRL_RIGHT) camera->target_yaw -= 1.55f * dt;
    } else {
        if (buttons & PSP_CTRL_LTRIGGER)
            camera->target_yaw += 1.85f * dt;
        if (buttons & PSP_CTRL_RTRIGGER)
            camera->target_yaw -= 1.85f * dt;
    }

    if (buttons & PSP_CTRL_SELECT) {
        if (buttons & PSP_CTRL_UP) camera->target_pitch -= 0.65f * dt;
        if (buttons & PSP_CTRL_DOWN) camera->target_pitch += 0.65f * dt;
    } else if (!player->aiming &&
               !(buttons & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) &&
               speed > 0.70f) {
        camera->target_yaw += angle_delta(camera->target_yaw, player->yaw) *
                              (1.0f - expf(-1.35f * dt));
    }

    camera->target_pitch = clampf(camera->target_pitch, -0.18f, 0.48f);
    /* Aim tightens the shoulder camera; SELECT + SQUARE remains the manual zoom. */
    camera->target_distance = player->aiming ? 2.42f :
                              (((buttons & PSP_CTRL_SELECT) &&
                                (buttons & PSP_CTRL_SQUARE)) ? 3.25f :
                               (player->movement_state == PLAYER_STATE_SPRINT ? 5.05f : 4.65f));

    camera->yaw += angle_delta(camera->yaw, camera->target_yaw) *
                   (1.0f - expf(-9.0f * dt));
    camera->pitch = approach(camera->pitch,
                              camera->target_pitch + player->weapon_recoil * 0.045f,
                              5.0f, dt);
    camera->distance = approach(camera->distance, camera->target_distance, 4.0f, dt);

    {
        float target_fov = player->aiming ? 43.0f :
                           (player->movement_state == PLAYER_STATE_SPRINT ? 64.0f :
                           (player->movement_state == PLAYER_STATE_RUN ? 61.0f : 59.0f));
        camera->fov = approach(camera->fov, target_fov, 3.5f, dt);
    }

    sin_yaw = sinf(camera->yaw);
    cos_yaw = cosf(camera->yaw);
    {
        const float shoulder = player->aiming ? -0.78f : camera->shoulder_offset;
        desired_x = player->x + sin_yaw * camera->distance +
                    cos_yaw * shoulder;
        desired_y = player->y + camera->height +
                    sinf(camera->pitch) * camera->distance;
        desired_z = player->z - cos_yaw * camera->distance +
                    sin_yaw * shoulder;
    }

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


void player_apply_hit(Player *player, float direction_x, float direction_z,
                      float impulse, float damage)
{
    float length;
    float local_right, local_forward;

    if (player == 0) return;
    if (damage > 0.0f)
        player->health = clampf(player->health - damage, 0.0f, 100.0f);

    length = sqrtf(direction_x * direction_x + direction_z * direction_z);
    if (length > 0.0001f) {
        direction_x /= length;
        direction_z /= length;
    } else {
        direction_x = -sinf(player->yaw);
        direction_z = -cosf(player->yaw);
    }

    player->hit_direction_x = direction_x;
    player->hit_direction_z = direction_z;
    player->hit_reaction_strength = fmaxf(player->hit_reaction_strength,
                                           clampf(impulse / 8.0f, 0.18f, 1.0f));
    player->hit_reaction_timer = fmaxf(player->hit_reaction_timer,
                                       damage > 0.0f ? 0.42f : 0.30f);

    if (impulse > 0.0f) {
        const float push = clampf(impulse * 0.15f, 0.0f, 2.6f);
        player->vx += direction_x * push;
        player->vz += direction_z * push;
    }

    if (impulse >= 6.0f && player->grounded &&
        player->fall_timer <= 0.0f && player->getup_timer <= 0.0f) {
        local_right = direction_x * cosf(player->yaw) -
                      direction_z * sinf(player->yaw);
        local_forward = direction_x * sinf(player->yaw) +
                        direction_z * cosf(player->yaw);
        player->body_pitch = clampf(-local_forward * 1.08f, -1.12f, 1.12f);
        player->body_roll = clampf(local_right * 1.00f, -1.02f, 1.02f);
        if (fabsf(player->body_pitch) + fabsf(player->body_roll) < 0.35f)
            player->body_pitch = 0.58f;
        player->fall_timer = clampf(0.72f + (impulse - 6.0f) * 0.055f,
                                    0.72f, 1.22f);
        player->ragdoll_blend = 1.0f;
        player->grounded = 1;
        player->vy = 0.0f;
        player->landing_timer = 0.0f;
        player->jump_buffer_time = 0.0f;
    }
}

static void update_motion_state(Player *player, float input_amount,
                                float horizontal_speed, int sprint_requested,
                                int run_requested, float dt)
{
    float speed_reference;

    if (player->fall_timer > 0.0f) {
        player->movement_state = PLAYER_STATE_FALLEN;
    } else if (player->getup_timer > 0.0f) {
        player->movement_state = PLAYER_STATE_GET_UP;
    } else if (player->hit_reaction_timer > 0.0f && player->grounded) {
        player->movement_state = PLAYER_STATE_STAGGER;
    } else if (!player->grounded) {
        player->movement_state = player->vy > 0.12f ?
                                 PLAYER_STATE_JUMP_RISE : PLAYER_STATE_JUMP_FALL;
    } else if (player->landing_timer > 0.0f) {
        player->movement_state = PLAYER_STATE_LAND;
    } else if (horizontal_speed < 0.16f || input_amount < 0.05f) {
        player->movement_state = PLAYER_STATE_IDLE;
    } else if (sprint_requested) {
        player->movement_state = PLAYER_STATE_SPRINT;
    } else if (run_requested) {
        player->movement_state = PLAYER_STATE_RUN;
    } else {
        player->movement_state = PLAYER_STATE_WALK;
    }

    speed_reference = player->movement_state == PLAYER_STATE_SPRINT ? 5.5f :
                      (player->movement_state == PLAYER_STATE_RUN ? 3.7f : 2.2f);

    player->gait_blend = approach(player->gait_blend,
                                  player->grounded && player->movement_state != PLAYER_STATE_LAND &&
                                  player->movement_state != PLAYER_STATE_STAGGER &&
                                  player->movement_state != PLAYER_STATE_FALLEN &&
                                  player->movement_state != PLAYER_STATE_GET_UP ?
                                  clampf(horizontal_speed / speed_reference, 0.0f, 1.0f) : 0.0f,
                                  8.5f, dt);
    player->run_blend = approach(player->run_blend,
                                 player->movement_state == PLAYER_STATE_RUN ? 1.0f : 0.0f,
                                 7.0f, dt);
    player->sprint_blend = approach(player->sprint_blend,
                                    player->movement_state == PLAYER_STATE_SPRINT ? 1.0f : 0.0f,
                                    6.0f, dt);
    player->air_blend = approach(player->air_blend,
                                 player->grounded ? 0.0f : 1.0f,
                                 player->grounded ? 10.0f : 7.0f, dt);
    player->landing_blend = approach(player->landing_blend,
                                     player->movement_state == PLAYER_STATE_LAND ? 1.0f : 0.0f,
                                     player->movement_state == PLAYER_STATE_LAND ? 18.0f : 8.0f,
                                     dt);

    if (player->gait_blend > 0.01f && player->grounded) {
        const float cadence = player->movement_state == PLAYER_STATE_SPRINT ? 13.0f :
                              (player->movement_state == PLAYER_STATE_RUN ? 10.5f : 7.8f);
        player->gait_phase += cadence * clampf(horizontal_speed / speed_reference, 0.25f, 1.15f) * dt;
        if (player->gait_phase > GTA_TAU * 100.0f)
            player->gait_phase = fmodf(player->gait_phase, GTA_TAU);
    }

    player->animation_time += dt;
    if (player->animation_time > GTA_TAU * 100.0f)
        player->animation_time = fmodf(player->animation_time, GTA_TAU);
}

void player_update(Player *player, GameCamera *camera,
                   const SceCtrlData *pad, float dt)
{
    /* PSP analog X is mirrored relative to the current camera/view basis. */
    float side = apply_dead_zone((128.0f - (float)pad->Lx) / 127.0f);
    float forward = apply_dead_zone((128.0f - (float)pad->Ly) / 127.0f);
    float move_x, move_z, input_length;
    float target_speed, target_vx, target_vz, horizontal_speed;
    float acceleration, friction;
    float max_air_speed;
    unsigned int pressed;
    int run_requested, sprint_requested;
    int was_grounded;
    float vertical_impact = 0.0f;

    if (dt <= 0.0f) return;
    dt = clampf(dt, 0.0f, 0.05f);
    pressed = pad->Buttons & ~player->previous_buttons;
    was_grounded = player->grounded;

    /* The capsule remains stable while the rendered body falls and recovers. */
    if (player->fall_timer > 0.0f) {
        player->fall_timer = fmaxf(0.0f, player->fall_timer - dt);
        if (player->fall_timer <= 0.0f) player->getup_timer = 0.78f;
        player->ragdoll_blend = approach(player->ragdoll_blend, 1.0f, 10.0f, dt);
        player->vx *= expf(-2.8f * dt);
        player->vz *= expf(-2.8f * dt);
        player->x += player->vx * dt;
        player->z += player->vz * dt;
        player->y = GROUND_Y;
        player->vy = 0.0f;
        player->grounded = 1;
        player->gait_blend = approach(player->gait_blend, 0.0f, 12.0f, dt);
        player->run_blend = approach(player->run_blend, 0.0f, 10.0f, dt);
        player->sprint_blend = approach(player->sprint_blend, 0.0f, 10.0f, dt);
        player->hit_reaction_timer = fmaxf(0.0f, player->hit_reaction_timer - dt);
        player->animation_time += dt;
        player->movement_state = PLAYER_STATE_FALLEN;
        update_camera(player, camera, pad, vector_length(player->vx, player->vz), dt);
        player->previous_buttons = pad->Buttons;
        return;
    }

    if (player->getup_timer > 0.0f) {
        player->getup_timer = fmaxf(0.0f, player->getup_timer - dt);
        player->body_pitch = approach(player->body_pitch, 0.0f, 2.7f, dt);
        player->body_roll = approach(player->body_roll, 0.0f, 2.7f, dt);
        player->ragdoll_blend = approach(player->ragdoll_blend, 0.0f, 2.4f, dt);
        player->vx *= expf(-4.0f * dt);
        player->vz *= expf(-4.0f * dt);
        player->x += player->vx * dt;
        player->z += player->vz * dt;
        player->y = GROUND_Y;
        player->vy = 0.0f;
        player->grounded = 1;
        player->gait_blend = approach(player->gait_blend, 0.0f, 10.0f, dt);
        player->run_blend = approach(player->run_blend, 0.0f, 10.0f, dt);
        player->sprint_blend = approach(player->sprint_blend, 0.0f, 10.0f, dt);
        player->animation_time += dt;
        player->movement_state = PLAYER_STATE_GET_UP;
        if (player->getup_timer <= 0.0f) {
            player->ragdoll_blend = 0.0f;
            player->body_pitch = player->body_roll = 0.0f;
        }
        update_camera(player, camera, pad, vector_length(player->vx, player->vz), dt);
        player->previous_buttons = pad->Buttons;
        return;
    }

    if (!(pad->Buttons & PSP_CTRL_SELECT)) {
        if (!player->aiming) {
            if (pad->Buttons & PSP_CTRL_LEFT) side = -1.0f;
            if (pad->Buttons & PSP_CTRL_RIGHT) side = 1.0f;
        }
        if (pad->Buttons & PSP_CTRL_UP) forward = 1.0f;
        if (pad->Buttons & PSP_CTRL_DOWN) forward = -1.0f;
    }

    input_length = vector_length(side, forward);
    if (input_length > 1.0f) {
        side /= input_length;
        forward /= input_length;
        input_length = 1.0f;
    }

    move_x = side * cosf(camera->yaw) + forward * sinf(camera->yaw);
    move_z = -side * sinf(camera->yaw) + forward * cosf(camera->yaw);

    run_requested = !player->aiming && (pad->Buttons & PSP_CTRL_CIRCLE) != 0;
    sprint_requested = !player->aiming && (pad->Buttons & PSP_CTRL_SQUARE) != 0;

    target_speed = sprint_requested ? 5.5f : (run_requested ? 3.7f : 2.2f);
    target_vx = move_x * target_speed * input_length;
    target_vz = move_z * target_speed * input_length;

    if (pressed & PSP_CTRL_CROSS)
        player->jump_buffer_time = JUMP_BUFFER_SECONDS;
    else
        player->jump_buffer_time = fmaxf(0.0f, player->jump_buffer_time - dt);

    if (player->grounded)
        player->coyote_time = COYOTE_SECONDS;
    else
        player->coyote_time = fmaxf(0.0f, player->coyote_time - dt);

    if (player->jump_buffer_time > 0.0f && player->coyote_time > 0.0f) {
        player->vy = 6.35f;
        player->grounded = 0;
        player->jump_buffer_time = 0.0f;
        player->coyote_time = 0.0f;
        player->landing_timer = 0.0f;
        player->air_time = 0.0f;
    }

    if (player->grounded) {
        if (input_length > 0.04f) {
            const float direction_dot = player->vx * move_x + player->vz * move_z;
            const float current_speed = vector_length(player->vx, player->vz);
            acceleration = direction_dot < -0.05f ? 23.0f :
                           (sprint_requested ? 15.5f : (run_requested ? 13.5f : 10.5f));
            if (current_speed > target_speed && direction_dot > 0.0f)
                acceleration *= 0.55f;

            {
                const float dx = target_vx - player->vx;
                const float dz = target_vz - player->vz;
                const float delta = vector_length(dx, dz);
                const float max_delta = acceleration * dt;
                if (delta > max_delta && delta > 0.0001f) {
                    player->vx += dx * (max_delta / delta);
                    player->vz += dz * (max_delta / delta);
                } else {
                    player->vx = target_vx;
                    player->vz = target_vz;
                }
            }
        } else {
            friction = 9.0f;
            apply_ground_friction(player, friction, dt);
        }
    } else {
        /* Air steering is deliberately weaker; momentum is preserved in flight. */
        const float air_acceleration = 2.15f;
        player->vx += move_x * input_length * air_acceleration * dt;
        player->vz += move_z * input_length * air_acceleration * dt;
        max_air_speed = sprint_requested ? 5.5f : 4.7f;
        horizontal_speed = vector_length(player->vx, player->vz);
        if (horizontal_speed > max_air_speed) {
            const float scale = max_air_speed / horizontal_speed;
            player->vx *= scale;
            player->vz *= scale;
        }
        player->vx *= expf(-0.12f * dt);
        player->vz *= expf(-0.12f * dt);
    }

    if (!player->grounded) {
        const float gravity = player->vy > 0.0f ? 18.0f : 23.5f;
        player->vy -= gravity * dt;
        /* Releasing jump early shortens the jump arc. */
        if (!(pad->Buttons & PSP_CTRL_CROSS) && player->vy > 0.0f)
            player->vy -= 13.0f * dt;
        player->air_time += dt;
    }

    vertical_impact = player->vy;
    player->x += player->vx * dt;
    player->y += player->vy * dt;
    player->z += player->vz * dt;

    capsule_resolve_world(player);

    if (!was_grounded && player->grounded) {
        const float impact_speed = fabsf(vertical_impact);
        player->landing_impact = clampf(impact_speed / 8.5f, 0.0f, 1.0f);
        player->landing_timer = LANDING_SECONDS +
                                clampf(impact_speed * 0.026f, 0.0f, 0.22f);
        player->air_time = 0.0f;
        /* A hard landing briefly absorbs forward momentum instead of snapping
           straight back to full running speed. */
        if (impact_speed > 5.0f) {
            const float retain = 1.0f - player->landing_impact * 0.13f;
            player->vx *= retain;
            player->vz *= retain;
        }
        if (impact_speed > 10.5f)
            player_apply_hit(player, -sinf(player->yaw), -cosf(player->yaw),
                             impact_speed * 0.62f, 0.0f);
    } else if (player->grounded && player->landing_timer > 0.0f) {
        player->landing_timer = fmaxf(0.0f, player->landing_timer - dt);
    }
    player->landing_impact = approach(player->landing_impact, 0.0f, 2.6f, dt);

    horizontal_speed = vector_length(player->vx, player->vz);
    player->hit_reaction_timer = fmaxf(0.0f, player->hit_reaction_timer - dt);
    player->hit_reaction_strength = approach(player->hit_reaction_strength,
                                              0.0f, 3.5f, dt);
    if (player->aiming) {
        player->yaw += angle_delta(player->yaw, camera->yaw) *
                       (1.0f - expf(-14.0f * dt));
    } else if (input_length > 0.08f && horizontal_speed > 0.12f) {
        const float desired_yaw = atan2f(player->vx, player->vz);
        player->yaw += angle_delta(player->yaw, desired_yaw) *
                       (1.0f - expf(-11.0f * dt));
    }

    {
        const float local_side = player->vx * cosf(player->yaw) -
                                 player->vz * sinf(player->yaw);
        const float local_forward = player->vx * sinf(player->yaw) +
                                    player->vz * cosf(player->yaw);
        player->move_lean = approach(player->move_lean,
                                     clampf(-local_side * 0.040f, -0.20f, 0.20f),
                                     7.5f, dt);
        player->turn_lean = approach(player->turn_lean,
                                     clampf(angle_delta(player->yaw,
                                                       camera->yaw) * 0.10f,
                                            -0.12f, 0.12f),
                                     6.0f, dt);
        player->weapon_sway = approach(player->weapon_sway,
                                       player->aiming ? 0.0f :
                                       clampf(local_side * 0.012f, -0.035f, 0.035f),
                                       5.0f, dt);
        (void)local_forward;
    }
    update_motion_state(player, input_length, horizontal_speed,
                        sprint_requested, run_requested, dt);
    update_camera(player, camera, pad, horizontal_speed, dt);
    player->previous_buttons = pad->Buttons;
}
