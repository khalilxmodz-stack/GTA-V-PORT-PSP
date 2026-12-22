#include "animation.h"

#include <math.h>

#define ANIM_PI 3.14159265358979323846f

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

static void rotate_about_x(float *y, float *z,
                           float pivot_y, float pivot_z, float angle)
{
    const float c = cosf(angle);
    const float s = sinf(angle);
    const float dy = *y - pivot_y;
    const float dz = *z - pivot_z;
    *y = pivot_y + c * dy - s * dz;
    *z = pivot_z + s * dy + c * dz;
}

void animation_deform_vertices(const GtaVertex *source,
                               GtaVertex *destination,
                               unsigned int vertex_count,
                               const Player *player)
{
    const float phase = player->gait_phase;
    const float blend = clampf(player->gait_blend, 0.0f, 1.0f);
    const float run = clampf(player->sprint_blend, 0.0f, 1.0f);
    const float leg_amplitude = (0.38f + 0.36f * run) * blend;
    const float arm_amplitude = (0.25f + 0.27f * run) * blend;
    const float body_bob = blend * fabsf(sinf(phase * 2.0f)) *
                           (0.018f + 0.016f * run);
    const float idle_breath = (1.0f - blend) *
                              sinf(player->animation_time * 1.7f) * 0.006f;
    unsigned int i;

    for (i = 0; i < vertex_count; ++i) {
        const GtaVertex *src = &source[i];
        GtaVertex *dst = &destination[i];
        const float x = src->x;
        const float original_y = src->y;
        const float z = src->z;
        const float lateral = fabsf(x);
        const float side = x < 0.0f ? -1.0f : 1.0f;
        const float side_phase = phase + (side < 0.0f ? 0.0f : ANIM_PI);
        const float cycle = sinf(side_phase);
        float y = original_y;
        float out_z = z;
        float arm_weight, leg_weight;

        *dst = *src;

        /* Spatially weighted virtual bones: the supplied GLB is static and has no skin. */
        leg_weight = smoothstep(0.018f, 0.075f, lateral) *
                     (1.0f - smoothstep(0.78f, 0.99f, original_y));
        if (leg_weight > 0.001f) {
            const float leg_angle = cycle * leg_amplitude;
            const float knee_angle = fmaxf(0.0f, -cycle) *
                                     (0.20f + 0.34f * run) * blend;
            const float ankle_angle = cycle * -0.10f * blend;

            rotate_about_x(&y, &out_z, 0.94f, 0.0f, leg_angle);
            if (original_y < 0.53f)
                rotate_about_x(&y, &out_z, 0.49f, 0.0f, knee_angle);
            if (original_y < 0.18f)
                rotate_about_x(&y, &out_z, 0.13f, 0.0f, ankle_angle);

            dst->y = original_y + (y - original_y) * leg_weight;
            dst->z = z + (out_z - z) * leg_weight;
        }

        arm_weight = smoothstep(0.12f, 0.25f, lateral) *
                     smoothstep(0.91f, 1.04f, original_y) *
                     (1.0f - smoothstep(1.56f, 1.72f, original_y));
        if (arm_weight > 0.001f) {
            float arm_y = original_y;
            float arm_z = z;
            const float arm_angle = -cycle * arm_amplitude;

            rotate_about_x(&arm_y, &arm_z, 1.43f, 0.0f, arm_angle);
            if (original_y < 1.27f) {
                const float elbow_bend = fmaxf(0.0f, cycle) *
                                         (0.12f + 0.22f * run) * blend;
                rotate_about_x(&arm_y, &arm_z, 1.19f, 0.0f, elbow_bend);
            }

            dst->y += (arm_y - original_y) * arm_weight;
            dst->z += (arm_z - z) * arm_weight;
        }

        /* Torso bounce and subtle head counter-motion; feet stay near ground. */
        if (original_y > 0.70f) {
            const float torso_weight = smoothstep(0.70f, 0.94f, original_y);
            dst->y += (body_bob + idle_breath) * torso_weight;
        }
        if (original_y > 1.60f) {
            float head_y = dst->y;
            float head_z = dst->z;
            const float head_pitch = -sinf(phase) * 0.035f * blend;
            rotate_about_x(&head_y, &head_z, 1.57f, 0.0f, head_pitch);
            dst->y = head_y;
            dst->z = head_z;
        }
    }
}
