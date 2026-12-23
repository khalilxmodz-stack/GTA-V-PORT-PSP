#include "animation.h"

#include <math.h>

#define ANIM_PI 3.14159265358979323846f

typedef struct {
    float c, s;
    float pivot_y, pivot_z;
} RotationX;

static float clampf(float value, float low, float high)
{
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

static float smoothstep(float edge0, float edge1, float value)
{
    float t;
    if (edge1 <= edge0) return value >= edge1 ? 1.0f : 0.0f;
    t = clampf((value - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static RotationX make_rotation(float angle, float pivot_y, float pivot_z)
{
    RotationX result;
    result.c = cosf(angle);
    result.s = sinf(angle);
    result.pivot_y = pivot_y;
    result.pivot_z = pivot_z;
    return result;
}

static void apply_rotation(float *y, float *z, const RotationX *rotation)
{
    const float dy = *y - rotation->pivot_y;
    const float dz = *z - rotation->pivot_z;
    *y = rotation->pivot_y + rotation->c * dy - rotation->s * dz;
    *z = rotation->pivot_z + rotation->s * dy + rotation->c * dz;
}

void animation_deform_vertices(const GtaVertex *source,
                               GtaVertex *destination,
                               unsigned int vertex_count,
                               const Player *player)
{
    const float phase = player->gait_phase;
    const float gait = clampf(player->gait_blend, 0.0f, 1.0f);
    const float run = clampf(player->run_blend, 0.0f, 1.0f);
    const float sprint = clampf(player->sprint_blend, 0.0f, 1.0f);
    const float air = clampf(player->air_blend, 0.0f, 1.0f);
    const float land = clampf(player->landing_blend, 0.0f, 1.0f);
    const float aim = player->aiming ? 1.0f : 0.0f;
    const float vehicle_enter = clampf(player->vehicle_enter_blend, 0.0f, 1.0f);
    const float recoil = clampf(player->weapon_recoil, 0.0f, 1.0f);
    const float ragdoll = clampf(player->ragdoll_blend, 0.0f, 1.0f);
    const float hit = clampf(player->hit_reaction_strength, 0.0f, 1.0f);
    const float hit_flash = player->hit_reaction_timer > 0.0f ?
                            clampf(player->hit_reaction_timer / 0.42f, 0.0f, 1.0f) : 0.0f;
    const float stride_amplitude = 0.20f * gait * (1.0f - run) * (1.0f - sprint) +
                                   0.37f * gait * run * (1.0f - sprint) +
                                   0.55f * gait * sprint;
    const float arm_amplitude = 0.15f * gait * (1.0f - run) * (1.0f - sprint) +
                                0.30f * gait * run * (1.0f - sprint) +
                                0.43f * gait * sprint;
    const float body_bob = gait * fabsf(sinf(phase * 2.0f)) *
                           (0.010f + 0.020f * run + 0.030f * sprint);
    const float idle_breath = (1.0f - gait) * (1.0f - air) *
                              sinf(player->animation_time * 1.7f) * 0.006f;
    const float jump_tuck = air * (0.10f + 0.15f * clampf(player->air_time * 2.0f, 0.0f, 1.0f));
    const float landing_crouch = land * (0.14f + 0.18f * player->landing_impact);
    RotationX leg[2], knee[2], ankle[2], arm[2], elbow[2], wrist[2], head;
    RotationX jump_leg[2], jump_arm[2], torso_lean_rotation;
    float cycle_values[2];
    unsigned int side_index, i;

    /* Calculate virtual joint rotations once per frame. */
    for (side_index = 0; side_index < 2; ++side_index) {
        const float side_phase = phase + (side_index == 0 ? 0.0f : ANIM_PI);
        const float cycle = sinf(side_phase);
        cycle_values[side_index] = cycle;
        const float opposite_cycle = sinf(side_phase + ANIM_PI);
        const float knee_flex = fmaxf(0.0f, -cycle) *
                                (0.12f + 0.18f * run + 0.29f * sprint) * gait;
        const float elbow_flex = fmaxf(0.0f, cycle) *
                                 (0.12f + 0.13f * run + 0.22f * sprint) * gait;

        leg[side_index] = make_rotation(
            cycle * stride_amplitude +
            (side_index == 0 ? -0.32f : 0.32f) * ragdoll +
            (side_index == 0 ? 1.0f : -1.0f) * hit * hit_flash * 0.10f,
            0.94f, 0.0f);
        knee[side_index] = make_rotation(knee_flex +
            (0.42f + 0.10f * sinf(player->animation_time * 9.0f + side_phase)) * ragdoll,
            0.49f, 0.0f);
        ankle[side_index] = make_rotation(-cycle * 0.10f * gait, 0.13f, 0.0f);
        arm[side_index] = make_rotation(
            -cycle * arm_amplitude * (1.0f - aim) +
            (side_index == 0 ? 0.70f : 0.78f) * aim +
            (side_index == 0 ? 0.36f : 0.18f) * vehicle_enter +
            (side_index == 0 ? -1.0f : 1.0f) * player->landing_impact * land * 0.22f +
            (side_index == 0 ? -0.72f : 0.72f) * ragdoll +
            (side_index == 0 ? -1.0f : 1.0f) * hit * hit_flash * 0.34f +
            0.11f * recoil,
            1.43f, 0.0f);
        elbow[side_index] = make_rotation(
            elbow_flex * (1.0f - aim) - 0.48f * aim -
            0.18f * vehicle_enter + 0.10f * recoil +
            0.38f * ragdoll + 0.22f * hit * hit_flash,
            1.19f, 0.0f);
        wrist[side_index] = make_rotation(
            -cycle * (0.055f + 0.055f * run + 0.075f * sprint) * gait * (1.0f - aim) +
            sinf(player->animation_time * 1.9f + side_phase) *
            (0.018f + 0.012f * (1.0f - gait)),
            0.98f, 0.0f);
        jump_leg[side_index] = make_rotation(jump_tuck * (0.70f + 0.15f * opposite_cycle),
                                             0.94f, 0.0f);
        jump_arm[side_index] = make_rotation((side_index == 0 ? -1.0f : 1.0f) *
                                             (0.10f + 0.08f * air), 1.43f, 0.0f);
    }
    head = make_rotation(-sinf(phase) * 0.025f * gait - 0.04f * land +
                         hit * hit_flash * 0.16f +
                         ragdoll * sinf(player->animation_time * 7.0f) * 0.10f,
                         1.57f, 0.0f);
    torso_lean_rotation = make_rotation(
        gait * (0.025f + 0.045f * run + 0.075f * sprint) + 0.018f * aim +
        air * (player->vy > 0.0f ? 0.035f : -0.025f) +
        0.055f * aim + 0.085f * vehicle_enter +
        player->landing_impact * land * 0.045f + 0.025f * recoil +
        player->move_lean + player->turn_lean +
        (player->hit_direction_z * 0.10f - player->hit_direction_x * 0.06f) *
            hit * hit_flash,
        0.98f, 0.0f);

    for (i = 0; i < vertex_count; ++i) {
        const GtaVertex *src = &source[i];
        GtaVertex *dst = &destination[i];
        const float original_y = src->y;
        const float z = src->z;
        const float lateral = fabsf(src->x);
        const unsigned int side = src->x < 0.0f ? 0U : 1U;
        const float cycle = cycle_values[side];
        float y = original_y;
        float out_z = z;
        float arm_weight, leg_weight, hand_weight;

        *dst = *src;

        /* Legs: hip swing, knee flex and small ankle follow-through. */
        leg_weight = smoothstep(0.025f, 0.095f, lateral) *
                     (1.0f - smoothstep(0.76f, 0.96f, original_y));
        if (leg_weight > 0.001f) {
            float walking_y, walking_z;
            apply_rotation(&y, &out_z, &leg[side]);
            if (original_y < 0.55f)
                apply_rotation(&y, &out_z, &knee[side]);
            if (original_y < 0.18f)
                apply_rotation(&y, &out_z, &ankle[side]);

            walking_y = y;
            walking_z = out_z;
            y = original_y + (walking_y - original_y) * (1.0f - air);
            out_z = z + (walking_z - z) * (1.0f - air);

            {
                float jump_y = original_y;
                float jump_z = z;
                apply_rotation(&jump_y, &jump_z, &jump_leg[side]);
                y += (jump_y - original_y) * air;
                out_z += (jump_z - z) * air;
            }

            /* Lift the swinging foot instead of sliding both shoes on the floor. */
            if (original_y < 0.16f) {
                const float foot_lift = fmaxf(0.0f, cycle) *
                                        (0.055f + 0.045f * sprint) * gait;
                y += foot_lift;
            }

            /* Land with bent knees and a small body compression. */
            y -= landing_crouch * smoothstep(0.08f, 0.82f, original_y) *
                 (1.0f - smoothstep(0.82f, 0.98f, original_y));
            dst->y = original_y + (y - original_y) * leg_weight;
            dst->z = z + (out_z - z) * leg_weight;
        }

        /* Arms use their own opposite swing and elbow bend. */
        arm_weight = smoothstep(0.11f, 0.24f, lateral) *
                     smoothstep(0.90f, 1.04f, original_y) *
                     (1.0f - smoothstep(1.55f, 1.72f, original_y));
        if (arm_weight > 0.001f) {
            float swing_y = original_y;
            float swing_z = z;
            float jump_y = original_y;
            float jump_z = z;
            const float hand_curl = clampf(
                0.12f * run + 0.24f * sprint + 0.16f * air +
                0.035f * fabsf(cycle) * gait + 0.16f * aim, 0.0f, 0.55f);

            apply_rotation(&swing_y, &swing_z, &arm[side]);
            if (original_y < 1.28f)
                apply_rotation(&swing_y, &swing_z, &elbow[side]);
            if (original_y < 1.08f)
                apply_rotation(&swing_y, &swing_z, &wrist[side]);

            apply_rotation(&jump_y, &jump_z, &jump_arm[side]);
            dst->y += ((swing_y - original_y) * (1.0f - air) +
                       (jump_y - original_y) * air) * arm_weight;
            dst->z += ((swing_z - z) * (1.0f - air) +
                       (jump_z - z) * air) * arm_weight;
            dst->y += landing_crouch * 0.16f * arm_weight;

            /* The source mesh has no skeleton: gently flex the hand/wrist
               vertex region to add a readable relaxed-to-fist hand pose. */
            hand_weight = smoothstep(0.72f, 0.86f, original_y) *
                          (1.0f - smoothstep(1.02f, 1.12f, original_y)) *
                          smoothstep(0.15f, 0.25f, lateral);
            if (hand_weight > 0.001f) {
                const float inward = src->x < 0.0f ? 1.0f : -1.0f;
                dst->x += inward * lateral * hand_curl * 0.025f * hand_weight;
                dst->y += sinf(player->animation_time * 2.1f + phase + (side == 0U ? 0.0f : ANIM_PI)) *
                          0.006f * hand_weight;
            }
        }

        /* Torso compression, head counter-motion and subtle idle breathing. */
        if (original_y > 0.70f) {
            const float torso_weight = smoothstep(0.70f, 0.94f, original_y);
            if (lateral < 0.38f && original_y > 1.02f)
                apply_rotation(&dst->y, &dst->z, &torso_lean_rotation);
            dst->y += (body_bob + idle_breath) * torso_weight;
            dst->y -= landing_crouch * 0.28f * torso_weight;
        }
        if (original_y > 1.60f) {
            float head_y = dst->y;
            float head_z = dst->z;
            apply_rotation(&head_y, &head_z, &head);
            dst->y = head_y;
            dst->z = head_z;
        }
    }

    /* Rebuild flat triangle normals after vertex deformation so directional
       lighting follows the animated arms and legs instead of showing stale facets. */
    for (i = 0; i + 2 < vertex_count; i += 3) {
        GtaVertex *a = &destination[i];
        GtaVertex *b = &destination[i + 1];
        GtaVertex *c = &destination[i + 2];
        const float e1x = b->x - a->x;
        const float e1y = b->y - a->y;
        const float e1z = b->z - a->z;
        const float e2x = c->x - a->x;
        const float e2y = c->y - a->y;
        const float e2z = c->z - a->z;
        float nx = e1y * e2z - e1z * e2y;
        float ny = e1z * e2x - e1x * e2z;
        float nz = e1x * e2y - e1y * e2x;
        const float length = sqrtf(nx * nx + ny * ny + nz * nz);
        if (length > 0.000001f) {
            nx /= length;
            ny /= length;
            nz /= length;
        } else {
            nx = a->nx;
            ny = a->ny;
            nz = a->nz;
        }
        a->nx = b->nx = c->nx = nx;
        a->ny = b->ny = c->ny = ny;
        a->nz = b->nz = c->nz = nz;
    }
}
