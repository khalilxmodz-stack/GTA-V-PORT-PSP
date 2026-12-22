#include "player.h"

#include <math.h>
#include <string.h>
#include "world.h"

#define GTA_PI 3.14159265358979323846f
#define GTA_TAU (GTA_PI * 2.0f)
#define GROUND_Y 0.0f
#define FLOOR_HALF_EXTENT 42.0f
#define CAPSULE_SKIN 0.012f
#define JUMP_BUFFER_SECONDS 0.13f
#define COYOTE_SECONDS 0.10f
#define LANDING_SECONDS 0.22f

typedef WorldBox CollisionBox;

static const CollisionBox boundary_walls[4] = {
    { 42.0f, -1.0f, -42.0f, 43.0f, 5.0f, 42.0f},
    {-43.0f, -1.0f, -42.0f,-42.0f, 5.0f, 42.0f},
    {-42.0f, -1.0f,  42.0f, 42.0f, 5.0f, 43.0f},
    {-42.0f, -1.0f, -43.0f, 42.0f, 5.0f,-42.0f}
};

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
 * A vertical capsule is a line segment between its two spherical caps.
 * Resolve it against an axis-aligned box. The first prototype currently
 * uses four invisible boundary boxes; the same resolver can be reused by
 * streamed map collision boxes later.
 */
static int capsule_resolve_box(Player *player, const CollisionBox *box)
{
    const float radius = player->capsule.radius;
    const float segment_bottom = player->y + radius;
    const float segment_top = player->y + player->capsule.height - radius;
    const float segment_y = clampf((box->min_y + box->max_y) * 0.5f,
                                   segment_bottom, segment_top);
    const float closest_x = clampf(player->x, box->min_x, box->max_x);
    const float closest_y = clampf(segment_y, box->min_y, box->max_y);
    const float closest_z = clampf(player->z, box->min_z, box->max_z);
    float dx = player->x - closest_x;
    float dy = segment_y - closest_y;
    float dz = player->z - closest_z;
    float distance_squared = dx * dx + dy * dy + dz * dz;

    if (distance_squared >= radius * radius || distance_squared < 0.000001f) {
        if (distance_squared < 0.000001f &&
            segment_top >= box->min_y && segment_bottom <= box->max_y) {
            const float to_left = player->x - box->min_x;
            const float to_right = box->max_x - player->x;
            const float to_back = player->z - box->min_z;
            const float to_front = box->max_z - player->z;
            float smallest = to_left;
            int face = 0;

            if (to_right < smallest) { smallest = to_right; face = 1; }
            if (to_back < smallest) { smallest = to_back; face = 2; }
            if (to_front < smallest) { smallest = to_front; face = 3; }

            if (face == 0) { player->x = box->min_x - radius - CAPSULE_SKIN; player->vx = fminf(0.0f, player->vx); }
            if (face == 1) { player->x = box->max_x + radius + CAPSULE_SKIN; player->vx = fmaxf(0.0f, player->vx); }
            if (face == 2) { player->z = box->min_z - radius - CAPSULE_SKIN; player->vz = fminf(0.0f, player->vz); }
            if (face == 3) { player->z = box->max_z + radius + CAPSULE_SKIN; player->vz = fmaxf(0.0f, player->vz); }
            return 1;
        }
        return 0;
    }

    {
        const float distance = sqrtf(distance_squared);
        const float penetration = radius - distance + CAPSULE_SKIN;
        const float inverse_distance = 1.0f / distance;
        player->x += dx * inverse_distance * penetration;
        player->z += dz * inverse_distance * penetration;

        if (dx * player->vx + dz * player->vz < 0.0f) {
            const float normal_speed = (player->vx * dx + player->vz * dz) *
                                       inverse_distance * inverse_distance;
            player->vx -= normal_speed * dx;
            player->vz -= normal_speed * dz;
        }
    }
    return 1;
}

static int capsule_resolve_world(Player *player)
{
    unsigned int i;
    int collided = 0;

    /* The capsule foot is supported by the flat test floor. */
    if (player->y <= GROUND_Y) {
        player->y = GROUND_Y;
        if (player->vy < 0.0f) player->vy = 0.0f;
        player->grounded = 1;
    }

    for (i = 0; i < 4; ++i) {
        collided |= capsule_resolve_box(player, &boundary_walls[i]);
    }
    for (i = 0; i < WORLD_COLLISION_BOX_COUNT; ++i) {
        collided |= capsule_resolve_box(player, &world_collision_boxes[i]);
    }
    return collided;
}

void player_init(Player *player)
{
    memset(player, 0, sizeof(*player));
    player->grounded = 1;
    player->movement_state = PLAYER_STATE_IDLE;
    player->capsule.radius = 0.27f;
    player->capsule.height = 1.82f;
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


/* Segment against an expanded AABB. Returns the first hit fraction [0,1]. */
static int camera_ray_box(float ox, float oy, float oz,
                          float dx, float dy, float dz,
                          const CollisionBox *box, float *hit_fraction)
{
    const float expansion = 0.18f;
    const float mins[3] = {
        box->min_x - expansion, box->min_y - expansion, box->min_z - expansion
    };
    const float maxs[3] = {
        box->max_x + expansion, box->max_y + expansion, box->max_z + expansion
    };
    const float origins[3] = {ox, oy, oz};
    const float directions[3] = {dx, dy, dz};
    float t_min = 0.0f;
    float t_max = 1.0f;
    int axis;

    for (axis = 0; axis < 3; ++axis) {
        if (fabsf(directions[axis]) < 0.00001f) {
            if (origins[axis] < mins[axis] || origins[axis] > maxs[axis])
                return 0;
        } else {
            const float inverse = 1.0f / directions[axis];
            float t1 = (mins[axis] - origins[axis]) * inverse;
            float t2 = (maxs[axis] - origins[axis]) * inverse;
            if (t1 > t2) {
                const float swap = t1;
                t1 = t2;
                t2 = swap;
            }
            if (t1 > t_min) t_min = t1;
            if (t2 < t_max) t_max = t2;
            if (t_min > t_max) return 0;
        }
    }

    if (t_max < 0.0f || t_min > 1.0f) return 0;
    *hit_fraction = clampf(t_min, 0.0f, 1.0f);
    return 1;
}

static void camera_clip_against_world(const Player *player,
                                      float target_x, float target_y, float target_z,
                                      float *camera_x, float *camera_y, float *camera_z)
{
    CollisionBox box;
    float dx = *camera_x - target_x;
    float dy = *camera_y - target_y;
    float dz = *camera_z - target_z;
    float closest = 1.0f;
    float hit;
    unsigned int i;

    for (i = 0; i < 4; ++i) {
        if (camera_ray_box(target_x, target_y, target_z, dx, dy, dz,
                           &boundary_walls[i], &hit) && hit < closest)
            closest = hit;
    }
    for (i = 0; i < WORLD_COLLISION_BOX_COUNT; ++i) {
        if (camera_ray_box(target_x, target_y, target_z, dx, dy, dz,
                           &world_collision_boxes[i], &hit) && hit < closest)
            closest = hit;
    }

    if (closest < 1.0f) {
        /* Keep the camera just in front of the surface to avoid clipping. */
        closest = fmaxf(0.04f, closest - 0.035f);
        *camera_x = target_x + dx * closest;
        *camera_y = target_y + dy * closest;
        *camera_z = target_z + dz * closest;
    }
}

static void update_camera(Player *player, GameCamera *camera,
                          const SceCtrlData *pad, float speed, float dt)
{
    const unsigned int buttons = pad->Buttons;
    float desired_x, desired_y, desired_z;
    float target_x, target_y, target_z;
    float sin_yaw, cos_yaw;

    if (buttons & PSP_CTRL_LTRIGGER)
        camera->target_yaw += 1.85f * dt;
    if (buttons & PSP_CTRL_RTRIGGER)
        camera->target_yaw -= 1.85f * dt;

    if (buttons & PSP_CTRL_SELECT) {
        if (buttons & PSP_CTRL_UP) camera->target_pitch -= 0.65f * dt;
        if (buttons & PSP_CTRL_DOWN) camera->target_pitch += 0.65f * dt;
    } else if (!(buttons & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) && speed > 0.70f) {
        camera->target_yaw += angle_delta(camera->target_yaw, player->yaw) *
                              (1.0f - expf(-1.35f * dt));
    }

    camera->target_pitch = clampf(camera->target_pitch, -0.18f, 0.48f);
    /* SELECT + SQUARE is camera zoom; SQUARE alone is sprint. */
    camera->target_distance = ((buttons & PSP_CTRL_SELECT) &&
                              (buttons & PSP_CTRL_SQUARE)) ? 3.25f :
                              (player->movement_state == PLAYER_STATE_SPRINT ? 5.05f : 4.65f);

    camera->yaw += angle_delta(camera->yaw, camera->target_yaw) *
                   (1.0f - expf(-9.0f * dt));
    camera->pitch = approach(camera->pitch, camera->target_pitch, 5.0f, dt);
    camera->distance = approach(camera->distance, camera->target_distance, 4.0f, dt);

    {
        float target_fov = player->movement_state == PLAYER_STATE_SPRINT ? 64.0f :
                           (player->movement_state == PLAYER_STATE_RUN ? 61.0f : 59.0f);
        camera->fov = approach(camera->fov, target_fov, 3.5f, dt);
    }

    sin_yaw = sinf(camera->yaw);
    cos_yaw = cosf(camera->yaw);
    desired_x = player->x + sin_yaw * camera->distance +
                cos_yaw * camera->shoulder_offset;
    desired_y = player->y + camera->height +
                sinf(camera->pitch) * camera->distance;
    desired_z = player->z - cos_yaw * camera->distance +
                sin_yaw * camera->shoulder_offset;

    target_x = player->x;
    target_y = player->y + 1.02f;
    target_z = player->z;
    camera_clip_against_world(player, target_x, target_y, target_z,
                              &desired_x, &desired_y, &desired_z);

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

static void update_motion_state(Player *player, float input_amount,
                                float horizontal_speed, int sprint_requested,
                                int run_requested, float dt)
{
    float speed_reference;

    if (!player->grounded) {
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
                                  player->grounded && player->movement_state != PLAYER_STATE_LAND ?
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
    float side = apply_dead_zone(((float)pad->Lx - 128.0f) / 127.0f);
    float forward = apply_dead_zone((128.0f - (float)pad->Ly) / 127.0f);
    float move_x, move_z, input_length;
    float target_speed, target_vx, target_vz, horizontal_speed;
    float acceleration, friction;
    float max_air_speed;
    unsigned int pressed;
    int run_requested, sprint_requested;
    int was_grounded;

    if (dt <= 0.0f) return;
    dt = clampf(dt, 0.0f, 0.05f);
    pressed = pad->Buttons & ~player->previous_buttons;
    was_grounded = player->grounded;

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
        player->landing_timer = 0.0f;
        player->jump_buffer_time = 0.0f;
        camera->target_yaw = 0.0f;
    }

    input_length = vector_length(side, forward);
    if (input_length > 1.0f) {
        side /= input_length;
        forward /= input_length;
        input_length = 1.0f;
    }

    move_x = side * cosf(camera->yaw) + forward * sinf(camera->yaw);
    move_z = -side * sinf(camera->yaw) + forward * cosf(camera->yaw);

    run_requested = (pad->Buttons & PSP_CTRL_CIRCLE) != 0;
    sprint_requested = (pad->Buttons & PSP_CTRL_SQUARE) != 0;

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

    player->x += player->vx * dt;
    player->y += player->vy * dt;
    player->z += player->vz * dt;

    capsule_resolve_world(player);

    if (!was_grounded && player->grounded) {
        /* A short landing state blends into idle or locomotion. */
        player->landing_timer = LANDING_SECONDS;
        player->air_time = 0.0f;
    } else if (player->grounded && player->landing_timer > 0.0f) {
        player->landing_timer = fmaxf(0.0f, player->landing_timer - dt);
    }

    horizontal_speed = vector_length(player->vx, player->vz);
    if (input_length > 0.08f && horizontal_speed > 0.12f) {
        const float desired_yaw = atan2f(player->vx, player->vz);
        player->yaw += angle_delta(player->yaw, desired_yaw) *
                       (1.0f - expf(-11.0f * dt));
    }

    update_motion_state(player, input_length, horizontal_speed,
                        sprint_requested, run_requested, dt);
    update_camera(player, camera, pad, horizontal_speed, dt);
    player->previous_buttons = pad->Buttons;
}
