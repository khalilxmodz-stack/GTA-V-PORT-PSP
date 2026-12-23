#include "render.h"

#include <math.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspdisplay.h>
#include <pspkernel.h>

#include "generated_trevor.h"
#include "generated_vehicle.h"
#include "generated_weapon.h"
#include "runtime_assets.h"
#include "animation.h"
#include "game.h"

#define DISPLAY_WIDTH 480
#define DISPLAY_HEIGHT 272
#define BUFFER_WIDTH 512

static unsigned int __attribute__((aligned(16))) display_list[262144];
typedef struct {
    const GtaTexture *texture;
    GtaVertex *vertices;
    unsigned int vertex_count;
} TrevorDrawBatch;

static TrevorDrawBatch trevor_batches[TREVOR_MESH_COUNT];
static unsigned int trevor_batch_count;
static unsigned int trevor_mesh_batch[TREVOR_MESH_COUNT];
static unsigned int trevor_mesh_offset[TREVOR_MESH_COUNT];
static GtaVertex *animated_vertex_storage;
static unsigned int animated_vertex_count;
static float last_animation_time = -1.0f;

static float render_clampf(float value, float low, float high)
{
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

typedef struct { float x, y, z; } ShadowVertex;
typedef struct {
    unsigned int color;
    float x, y, z;
} FlatVertex;
typedef struct {
    unsigned int color;
    short x, y, z;
} OverlayVertex;

static ShadowVertex shadow_vertices[14] __attribute__((aligned(16)));
static FlatVertex flat_ground_vertices[6] __attribute__((aligned(16)));
static OverlayVertex overlay_vertices[512] __attribute__((aligned(16)));
static FlatVertex ramp_batch_vertices[GAME_RAMP_COUNT * 18] __attribute__((aligned(16)));
static FlatVertex barrier_batch_vertices[GAME_BARRIER_COUNT * 36] __attribute__((aligned(16)));


static void build_render_geometry(void)
{
    int i;

    shadow_vertices[0] = (ShadowVertex){0.0f, 0.018f, 0.0f};
    for (i = 0; i < 13; ++i) {
        const float angle = (float)i * 6.28318530718f / 12.0f;
        shadow_vertices[i + 1] = (ShadowVertex){
            cosf(angle), 0.018f, sinf(angle)
        };
    }

    sceKernelDcacheWritebackRange(shadow_vertices, sizeof(shadow_vertices));
}

static void setup_directional_light(void)
{
    ScePspFVector3 direction = {-0.35f, -1.0f, -0.28f};

    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &direction);
    sceGuLightColor(0, GU_DIFFUSE, GU_COLOR(0.95f, 0.88f, 0.78f, 1.0f));
    sceGuAmbient(GU_COLOR(0.42f, 0.46f, 0.54f, 1.0f));
    sceGuColorMaterial(GU_DIFFUSE | GU_AMBIENT);
    sceGuLightMode(GU_SINGLE_COLOR);
    sceGuEnable(GU_LIGHTING);
    sceGuEnable(GU_LIGHT0);
}

static void draw_flat_ground(const Player *player)
{
    const float half_size = 420.0f;
    const float x0 = player->x - half_size;
    const float x1 = player->x + half_size;
    const float z0 = player->z - half_size;
    const float z1 = player->z + half_size;
    const float y = -0.035f;
    const unsigned int color = GU_COLOR(0.02f, 0.12f, 0.98f, 1.0f);

    flat_ground_vertices[0] = (FlatVertex){color, x0, y, z0};
    flat_ground_vertices[1] = (FlatVertex){color, x0, y, z1};
    flat_ground_vertices[2] = (FlatVertex){color, x1, y, z1};
    flat_ground_vertices[3] = (FlatVertex){color, x0, y, z0};
    flat_ground_vertices[4] = (FlatVertex){color, x1, y, z1};
    flat_ground_vertices[5] = (FlatVertex){color, x1, y, z0};

    sceKernelDcacheWritebackRange(flat_ground_vertices, sizeof(flat_ground_vertices));

    /* Draw the blue floor independently of stale skybox depth values.
       The depth buffer is still cleared, so the vehicle and ramps depth-test normally. */
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_BLEND);
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDepthMask(GU_TRUE);
    sceGuColor(0xFFFFFFFF);
    sceGumMatrixMode(GU_MODEL);
    sceGumPushMatrix();
    sceGumLoadIdentity();
    sceGumDrawArray(GU_TRIANGLES,
                    GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    6, 0, flat_ground_vertices);
    sceGumPopMatrix();
    sceGuDepthMask(GU_FALSE);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
}

static void draw_ramps(const GameState *game)
{
    static const float local_positions[18][3] = {
        {-0.5f,0.0f,0.0f},{-0.5f,1.0f,1.0f},{0.5f,1.0f,1.0f},
        {-0.5f,0.0f,0.0f},{0.5f,1.0f,1.0f},{0.5f,0.0f,0.0f},
        {-0.5f,0.0f,0.0f},{-0.5f,0.0f,1.0f},{-0.5f,1.0f,1.0f},
        {0.5f,0.0f,0.0f},{0.5f,1.0f,1.0f},{0.5f,0.0f,1.0f},
        {-0.5f,1.0f,1.0f},{-0.5f,0.0f,1.0f},{0.5f,0.0f,1.0f},
        {-0.5f,1.0f,1.0f},{0.5f,0.0f,1.0f},{0.5f,1.0f,1.0f}
    };
    const unsigned int top = GU_COLOR(0.34f,0.39f,0.48f,1.0f);
    const unsigned int side = GU_COLOR(0.12f,0.17f,0.28f,1.0f);
    const unsigned int edge = GU_COLOR(0.78f,0.82f,0.90f,1.0f);
    unsigned int ri, vi, count = 0;

    for (ri = 0; ri < GAME_RAMP_COUNT; ++ri) {
        const GameRamp *ramp = &game->ramps[ri];
        const float c = cosf(ramp->yaw), s = sinf(ramp->yaw);
        for (vi = 0; vi < 18; ++vi) {
            const float lx = local_positions[vi][0] * ramp->width;
            const float ly = local_positions[vi][1] * ramp->height;
            const float lz = local_positions[vi][2] * ramp->length;
            const unsigned int color = vi < 6 ? top : (vi < 12 ? side : edge);
            ramp_batch_vertices[count++] = (FlatVertex){
                color,ramp->x+c*lx+s*lz,ly,ramp->z-s*lx+c*lz
            };
        }
    }
    sceKernelDcacheWritebackRange(ramp_batch_vertices,sizeof(ramp_batch_vertices));
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(GU_FALSE);
    sceGumMatrixMode(GU_MODEL);
    sceGumPushMatrix();
    sceGumLoadIdentity();
    sceGuDrawArray(GU_TRIANGLES,
                   GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_3D,
                   count,0,ramp_batch_vertices);
    sceGumPopMatrix();
}
static void draw_barriers(const GameState *game)
{
    static const unsigned char face_indices[6][6] = {
        {4,5,6,4,6,7}, {0,3,2,0,2,1},
        {0,4,7,0,7,3}, {1,2,6,1,6,5},
        {3,7,6,3,6,2}, {0,1,5,0,5,4}
    };
    static const unsigned int face_colors[6] = {
        GU_COLOR(0.38f,0.43f,0.51f,1.0f),
        GU_COLOR(0.19f,0.23f,0.29f,1.0f),
        GU_COLOR(0.24f,0.29f,0.36f,1.0f),
        GU_COLOR(0.24f,0.29f,0.36f,1.0f),
        GU_COLOR(0.58f,0.63f,0.70f,1.0f),
        GU_COLOR(0.14f,0.17f,0.22f,1.0f)
    };
    unsigned int bi, face, corner, out = 0;

    for (bi = 0; bi < GAME_BARRIER_COUNT; ++bi) {
        const GameBarrier *barrier = &game->barriers[bi];
        const float x = barrier->half_width, z = barrier->half_length;
        const float h = barrier->height;
        const float c = cosf(barrier->yaw), s = sinf(barrier->yaw);
        const float corners[8][3] = {
            {-x,0.0f,-z},{x,0.0f,-z},{x,h,-z},{-x,h,-z},
            {-x,0.0f,z},{x,0.0f,z},{x,h,z},{-x,h,z}
        };
        for (face = 0; face < 6; ++face) {
            for (corner = 0; corner < 6; ++corner) {
                const unsigned int index = face_indices[face][corner];
                const float lx = corners[index][0], lz = corners[index][2];
                barrier_batch_vertices[out++] = (FlatVertex){
                    face_colors[face],
                    barrier->x+c*lx+s*lz,
                    corners[index][1],
                    barrier->z-s*lx+c*lz
                };
            }
        }
    }
    sceKernelDcacheWritebackRange(barrier_batch_vertices,sizeof(barrier_batch_vertices));
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_DEPTH_TEST);
    sceGumMatrixMode(GU_MODEL);
    sceGumPushMatrix();
    sceGumLoadIdentity();
    sceGuDrawArray(GU_TRIANGLES,
                   GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_3D,
                   out,0,barrier_batch_vertices);
    sceGumPopMatrix();
}
static void draw_contact_shadow(const Player *player)
{
    ScePspFVector3 translation = {player->x, 0.0f, player->z};
    ScePspFVector3 scale;
    float alpha = 0.30f - player->y * 0.085f;

    if (alpha < 0.06f) alpha = 0.06f;
    if (alpha > 0.30f) alpha = 0.30f;
    scale.x = 0.58f * (1.0f + player->y * 0.08f);
    scale.y = 1.0f;
    scale.z = 0.88f * (1.0f + player->y * 0.10f);

    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_ONE_MINUS_SRC_ALPHA,0,0);
    sceGuColor(GU_COLOR(0.015f,0.020f,0.025f,alpha));

    sceGumMatrixMode(GU_MODEL);
    sceGumPushMatrix();
    sceGumLoadIdentity();
    sceGumTranslate(&translation);
    sceGumScale(&scale);
    sceGumDrawArray(GU_TRIANGLE_FAN,GU_VERTEX_32BITF|GU_TRANSFORM_3D,
                    14,0,shadow_vertices);
    sceGumPopMatrix();
    sceGuDisable(GU_BLEND);
}

static void allocate_animation_buffers(void)
{
    unsigned int i, batch, cursor = 0;
    memset(trevor_batches,0,sizeof(trevor_batches));
    memset(trevor_mesh_batch,0,sizeof(trevor_mesh_batch));
    memset(trevor_mesh_offset,0,sizeof(trevor_mesh_offset));
    trevor_batch_count = 0;
    animated_vertex_count = 0;
    animated_vertex_storage = 0;

    /* One aligned allocation; compatible mesh outputs are adjacent by texture. */
    for (i = 0; i < TREVOR_MESH_COUNT; ++i) {
        const GtaMesh *mesh = &trevor_meshes[i];
        for (batch = 0; batch < trevor_batch_count; ++batch)
            if (trevor_batches[batch].texture == mesh->texture) break;
        if (batch == trevor_batch_count) {
            trevor_batches[batch].texture = mesh->texture;
            ++trevor_batch_count;
        }
        trevor_mesh_batch[i] = batch;
        trevor_mesh_offset[i] = trevor_batches[batch].vertex_count;
        trevor_batches[batch].vertex_count += mesh->vertex_count;
        animated_vertex_count += mesh->vertex_count;
    }

    if (animated_vertex_count != 0) {
        animated_vertex_storage = (GtaVertex *)memalign(
            16,sizeof(GtaVertex)*animated_vertex_count);
        if (animated_vertex_storage != 0) {
            for (batch = 0; batch < trevor_batch_count; ++batch) {
                trevor_batches[batch].vertices = animated_vertex_storage + cursor;
                cursor += trevor_batches[batch].vertex_count;
            }
        } else {
            trevor_batch_count = 0;
        }
    }
    last_animation_time = -1.0f;
}

static void release_animation_buffers(void)
{
    if (animated_vertex_storage != 0) {
        free(animated_vertex_storage);
        animated_vertex_storage = 0;
    }
    animated_vertex_count = 0;
    trevor_batch_count = 0;
}

static void update_animated_meshes(const Player *player, float fps)
{
    unsigned int i;
    float interval = fps >= 42.0f ? 0.033f : (fps >= 25.0f ? 0.050f : 0.067f);
    const float elapsed = player->animation_time - last_animation_time;

    if (animated_vertex_storage == 0) return;
    if (last_animation_time >= 0.0f && elapsed >= 0.0f && elapsed < interval)
        return;

    for (i = 0; i < TREVOR_MESH_COUNT; ++i) {
        const GtaMesh *mesh = &trevor_meshes[i];
        GtaVertex *animated = trevor_batches[trevor_mesh_batch[i]].vertices +
                             trevor_mesh_offset[i];
        animation_deform_vertices(mesh->vertices,animated,mesh->vertex_count,player);
    }
    sceKernelDcacheWritebackRange(animated_vertex_storage,
                                  sizeof(GtaVertex)*animated_vertex_count);
    last_animation_time = player->animation_time;
}
static void draw_trevor(const Player *player, float fps)
{
    unsigned int i;
    update_animated_meshes(player,fps);

    sceGumMatrixMode(GU_MODEL);
    sceGumPushMatrix();
    sceGumLoadIdentity();

    {
        ScePspFVector3 translation = {player->x,player->y,player->z};
        ScePspFVector3 scale = {1.0f,1.0f,1.0f};
        ScePspFVector3 pivot = {0.0f,0.88f,0.0f};
        ScePspFVector3 inverse_pivot = {0.0f,-0.88f,0.0f};
        sceGumTranslate(&translation);
        sceGumRotateY(player->yaw);
        sceGumTranslate(&pivot);
        if (player->body_pitch != 0.0f) sceGumRotateX(player->body_pitch);
        if (player->body_roll != 0.0f) sceGumRotateZ(player->body_roll);
        sceGumTranslate(&inverse_pivot);
        if (!player->grounded) {
            scale.y = 1.012f;
            scale.x = 0.996f;
            scale.z = 0.996f;
        }
        sceGumScale(&scale);
    }

    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_5650,0,0,GU_FALSE);
    sceGuTexFilter(GU_NEAREST,GU_NEAREST);
    sceGuTexWrap(GU_REPEAT,GU_REPEAT);
    sceGuTexFunc(GU_TFX_MODULATE,GU_TCC_RGB);
    sceGuColor(0xFFFFFFFF);
    sceGuEnable(GU_LIGHTING);

    if (animated_vertex_storage != 0) {
        for (i = 0; i < trevor_batch_count; ++i) {
            const TrevorDrawBatch *batch = &trevor_batches[i];
            if (batch->texture != 0) {
                sceGuEnable(GU_TEXTURE_2D);
                sceGuTexImage(0,batch->texture->width,batch->texture->height,
                              batch->texture->width,batch->texture->pixels);
                sceGuTexFlush();
            } else {
                sceGuDisable(GU_TEXTURE_2D);
            }
            sceGumDrawArray(GU_TRIANGLES,
                            GU_TEXTURE_32BITF|GU_NORMAL_32BITF|
                            GU_VERTEX_32BITF|GU_TRANSFORM_3D,
                            batch->vertex_count,0,batch->vertices);
        }
    } else {
        /* Allocation failure fallback: keep the immutable original model visible. */
        for (i = 0; i < TREVOR_MESH_COUNT; ++i) {
            const GtaMesh *mesh = &trevor_meshes[i];
            if (mesh->texture != 0) {
                sceGuEnable(GU_TEXTURE_2D);
                sceGuTexImage(0,mesh->texture->width,mesh->texture->height,
                              mesh->texture->width,mesh->texture->pixels);
                sceGuTexFlush();
            } else {
                sceGuDisable(GU_TEXTURE_2D);
            }
            sceGumDrawArray(GU_TRIANGLES,
                            GU_TEXTURE_32BITF|GU_NORMAL_32BITF|
                            GU_VERTEX_32BITF|GU_TRANSFORM_3D,
                            mesh->vertex_count,0,mesh->vertices);
        }
    }

    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGumPopMatrix();
}


typedef struct {
    float u, v;
    float x, y, z;
} SkyVertex;

static unsigned int add_overlay_rect(unsigned int count, short x, short y,
                                     short width, short height, unsigned int color);

static SkyVertex sky_vertices[6] __attribute__((aligned(16)));

static void draw_static_model(const GtaMesh *meshes, unsigned int mesh_count,
                              float x, float y, float z, float yaw,
                              float pitch, float roll, float scale, unsigned int tint)
{
    unsigned int i;
    ScePspFVector3 translation = {x, y, z};
    ScePspFVector3 model_scale = {scale, scale, scale};

    sceGumMatrixMode(GU_MODEL);
    sceGumPushMatrix();
    sceGumLoadIdentity();
    sceGumTranslate(&translation);
    sceGumRotateY(yaw);
    if (pitch != 0.0f) sceGumRotateX(-pitch);
    if (roll != 0.0f) sceGumRotateZ(roll);
    sceGumScale(&model_scale);

    sceGuEnable(GU_LIGHTING);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_5650, 0, 0, GU_FALSE);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexWrap(GU_REPEAT, GU_REPEAT);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGB);
    sceGuColor(tint);

    for (i = 0; i < mesh_count; ++i) {
        const GtaMesh *mesh = &meshes[i];
        if (mesh->texture != 0) {
            sceGuEnable(GU_TEXTURE_2D);
            sceGuTexImage(0, mesh->texture->width, mesh->texture->height,
                          mesh->texture->width, mesh->texture->pixels);
            sceGuTexFlush();
        } else {
            sceGuDisable(GU_TEXTURE_2D);
        }
        sceGumDrawArray(GU_TRIANGLES,
                        GU_TEXTURE_32BITF | GU_NORMAL_32BITF |
                        GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        mesh->vertex_count, 0, mesh->vertices);
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGumPopMatrix();
}

static void draw_skybox(const ScePspFVector3 *eye,
                        const ScePspFVector3 *target)
{
    float fx = target->x - eye->x;
    float fy = target->y - eye->y;
    float fz = target->z - eye->z;
    float fl = sqrtf(fx * fx + fy * fy + fz * fz);
    float rx, rz, rl, ux, uy, uz;
    float cx, cy, cz;
    const float distance = 82.0f;
    const float half_width = 150.0f;
    const float half_height = 76.0f;
    float lx, ly, lz, tx, ty, tz, bx, by, bz, brx, bry, brz;

    if (fl < 0.001f) return;
    fx /= fl; fy /= fl; fz /= fl;
    rx = fz; rz = -fx;
    rl = sqrtf(rx * rx + rz * rz);
    if (rl < 0.001f) { rx = 1.0f; rz = 0.0f; rl = 1.0f; }
    rx /= rl; rz /= rl;
    ux = fy * rz;
    uy = fz * rx - fx * rz;
    uz = -fy * rx;
    {
        const float ul = sqrtf(ux * ux + uy * uy + uz * uz);
        if (ul > 0.001f) { ux /= ul; uy /= ul; uz /= ul; }
    }
    cx = eye->x + fx * distance;
    cy = eye->y + fy * distance;
    cz = eye->z + fz * distance;
    lx = cx - rx * half_width - ux * half_height;
    ly = cy - uy * half_height;
    lz = cz - rz * half_width - uz * half_height;
    tx = cx - rx * half_width + ux * half_height;
    ty = cy + uy * half_height;
    tz = cz - rz * half_width + uz * half_height;
    bx = cx + rx * half_width - ux * half_height;
    by = cy - uy * half_height;
    bz = cz + rz * half_width - uz * half_height;
    brx = cx + rx * half_width + ux * half_height;
    bry = cy + uy * half_height;
    brz = cz + rz * half_width + uz * half_height;

    sky_vertices[0] = (SkyVertex){0.0f, 0.0f, tx, ty, tz};
    sky_vertices[1] = (SkyVertex){0.0f, 1.0f, lx, ly, lz};
    sky_vertices[2] = (SkyVertex){1.0f, 1.0f, bx, by, bz};
    sky_vertices[3] = (SkyVertex){0.0f, 0.0f, tx, ty, tz};
    sky_vertices[4] = (SkyVertex){1.0f, 1.0f, bx, by, bz};
    sky_vertices[5] = (SkyVertex){1.0f, 0.0f, brx, bry, brz};
    sceKernelDcacheWritebackRange(sky_vertices, sizeof(sky_vertices));

    sceGuDisable(GU_DEPTH_TEST);
    sceGuDepthMask(GU_TRUE);
    sceGuDisable(GU_LIGHTING);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_5650, 0, 0, GU_FALSE);
    sceGuTexImage(0, PSP_SKYBOX_WIDTH, PSP_SKYBOX_HEIGHT,
                  PSP_SKYBOX_WIDTH, psp_skybox_texture.pixels);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
    sceGumDrawArray(GU_TRIANGLES,
                    GU_TEXTURE_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    6, 0, sky_vertices);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDepthMask(GU_FALSE);
    sceGuEnable(GU_DEPTH_TEST);
}

static void draw_vehicle_wheel(const GameVehicle *car, unsigned int wheel_index)
{
    const GtaMesh *meshes = 0;
    unsigned int mesh_count = 0, i;
    const float scale_value = 0.0028f;
    ScePspFVector3 translation = {car->x,car->y,car->z};
    ScePspFVector3 model_scale = {scale_value,scale_value,scale_value};
    ScePspFVector3 wheel_offset;

    switch (wheel_index) {
        case 0: meshes = vehicle_wheel_0_meshes; mesh_count = VEHICLE_WHEEL_0_MESH_COUNT; break;
        case 1: meshes = vehicle_wheel_1_meshes; mesh_count = VEHICLE_WHEEL_1_MESH_COUNT; break;
        case 2: meshes = vehicle_wheel_2_meshes; mesh_count = VEHICLE_WHEEL_2_MESH_COUNT; break;
        default: meshes = vehicle_wheel_3_meshes; mesh_count = VEHICLE_WHEEL_3_MESH_COUNT; break;
    }
    wheel_offset.x = vehicle_wheel_pivots[wheel_index][0] * scale_value;
    wheel_offset.y = vehicle_wheel_pivots[wheel_index][1] * scale_value +
                     car->wheels[wheel_index].suspension;
    wheel_offset.z = vehicle_wheel_pivots[wheel_index][2] * scale_value;

    sceGumMatrixMode(GU_MODEL);
    sceGumPushMatrix();
    sceGumLoadIdentity();
    sceGumTranslate(&translation);
    sceGumRotateY(car->yaw);
    if (car->pitch != 0.0f) sceGumRotateX(-car->pitch);
    if (car->roll != 0.0f) sceGumRotateZ(car->roll);
    sceGumTranslate(&wheel_offset);
    if (wheel_index == 1 || wheel_index == 3)
        sceGumRotateY(car->wheels[wheel_index].steer);
    sceGumRotateX(car->wheels[wheel_index].spin);
    sceGumScale(&model_scale);

    sceGuEnable(GU_LIGHTING);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuColor(GU_COLOR(0.14f,0.15f,0.17f,1.0f));
    for (i = 0; i < mesh_count; ++i) {
        const GtaMesh *mesh = &meshes[i];
        if (mesh->texture != 0) {
            sceGuEnable(GU_TEXTURE_2D);
            sceGuTexMode(GU_PSM_5650,0,0,GU_FALSE);
            sceGuTexImage(0,mesh->texture->width,mesh->texture->height,
                          mesh->texture->width,mesh->texture->pixels);
            sceGuTexFilter(GU_LINEAR,GU_LINEAR);
            sceGuTexFunc(GU_TFX_MODULATE,GU_TCC_RGB);
            sceGuTexFlush();
        } else {
            sceGuDisable(GU_TEXTURE_2D);
        }
        sceGumDrawArray(GU_TRIANGLES,
                        GU_TEXTURE_32BITF | GU_NORMAL_32BITF |
                        GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        mesh->vertex_count,0,mesh->vertices);
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGumPopMatrix();
}

static void draw_vehicle(const GameVehicle *car, const Player *player, float distance_sq)
{
    unsigned int i;
    if (distance_sq > 3600.0f)
        return;

    draw_static_model(vehicle_meshes,VEHICLE_MESH_COUNT,
                      car->x,car->y - car->suspension_compression * 0.065f,
                      car->z,car->yaw,car->pitch,car->roll,
                      0.0028f,GU_COLOR(0.40f,0.45f,0.52f,1.0f));

    /* At long range, the single-batch body remains visible; wheel detail is
       culled beyond the useful close-up range to save GE vertex throughput. */
    if (distance_sq < 2500.0f) {
        for (i = 0; i < GAME_WHEEL_COUNT; ++i)
            draw_vehicle_wheel(car,i);
    }
    (void)player;
}

static void draw_game_world(const Player *player, const GameState *game)
{
    const float yaw = player->yaw;
    const float right_x = cosf(yaw);
    const float right_z = -sinf(yaw);
    const float forward_x = sinf(yaw);
    const float forward_z = cosf(yaw);
    const float dx = game->vehicle.x - player->x;
    const float dz = game->vehicle.z - player->z;
    const float distance_sq = dx * dx + dz * dz;

    draw_vehicle(&game->vehicle,player,distance_sq);

    if (!game->vehicle.occupied) {
        const float recoil = player->weapon_recoil;
        draw_static_model(weapon_meshes,WEAPON_MESH_COUNT,
                          player->x + right_x * (0.22f + player->weapon_sway) +
                          forward_x * 0.18f,
                          player->y + 1.18f - recoil * 0.055f +
                          sinf(player->gait_phase * 2.0f) *
                          player->gait_blend * 0.012f,
                          player->z + right_z * (0.22f + player->weapon_sway) +
                          forward_z * 0.18f,
                          yaw - 1.57079632679f,
                          (player->aiming ? 0.035f : 0.0f) + recoil * 0.10f,
                          -player->turn_lean * 0.35f,0.78f,
                          GU_COLOR(0.24f,0.25f,0.27f,1.0f));
    }
}

static void draw_aim_overlay(const GameState *game)
{
    unsigned int count = 0;
    const int firing = game->muzzle_flash_time > 0.0f;
    const unsigned int color = firing ? GU_COLOR(1.0f, 0.05f, 0.03f, 1.0f) :
                                        GU_COLOR(1.0f, 0.02f, 0.02f, 0.96f);

    if (!game->aiming) return;

    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);

    /* A bold red horizontal aim line and a fine centre tick while L1 is held. */
    count = add_overlay_rect(count, 222, 135, 36, firing ? 3 : 2, color);
    count = add_overlay_rect(count, 239, 126, 2, 20, color);
    count = add_overlay_rect(count, 235, 133, 10, 5,
                             GU_COLOR(0.06f, 0.01f, 0.01f, 0.96f));
    count = add_overlay_rect(count, 238, 134, 4, 3, color);

    if (count)
        sceGuDrawArray(GU_SPRITES,
                       GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D,
                       count, 0, overlay_vertices);
    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_DEPTH_TEST);
}

static void draw_muzzle_flash(const Player *player, const GameState *game)
{
    FlatVertex flash[6] __attribute__((aligned(16)));
    const float yaw = player->yaw;
    const float rx = cosf(yaw);
    const float rz = -sinf(yaw);
    const float fx = sinf(yaw);
    const float fz = cosf(yaw);
    const float cx = player->x + rx * 0.22f + fx * 0.92f;
    const float cy = player->y + 1.24f;
    const float cz = player->z + rz * 0.22f + fz * 0.92f;
    const float r = 0.10f;
    const unsigned int color = GU_COLOR(1.0f, 0.72f, 0.22f, 0.95f);

    if (game->muzzle_flash_time <= 0.0f) return;
    flash[0] = (FlatVertex){color, cx - rx*r, cy - r, cz - rz*r};
    flash[1] = (FlatVertex){color, cx - rx*r, cy + r, cz - rz*r};
    flash[2] = (FlatVertex){color, cx + rx*r, cy + r, cz + rz*r};
    flash[3] = (FlatVertex){color, cx - rx*r, cy - r, cz - rz*r};
    flash[4] = (FlatVertex){color, cx + rx*r, cy + r, cz + rz*r};
    flash[5] = (FlatVertex){color, cx + rx*r, cy - r, cz + rz*r};
    sceKernelDcacheWritebackRange(flash, sizeof(flash));
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuDrawArray(GU_TRIANGLES,
                   GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                   6, 0, flash);
}

static void draw_weapon_tracer(const GameState *game)
{
    FlatVertex line[2] __attribute__((aligned(16)));
    FlatVertex sparks[6] __attribute__((aligned(16)));
    const float tracer_alpha = render_clampf(game->bullet_tracer_time / 0.060f, 0.0f, 1.0f);
    const float impact_alpha = render_clampf(game->impact_time / 0.18f, 0.0f, 1.0f);

    if (game->bullet_tracer_time <= 0.0f && game->impact_time <= 0.0f)
        return;

    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);

    if (game->bullet_tracer_time > 0.0f) {
        const unsigned int color = GU_COLOR(1.0f, 0.82f, 0.38f,
                                             0.88f * tracer_alpha);
        line[0] = (FlatVertex){color, game->tracer_start_x,
                               game->tracer_start_y, game->tracer_start_z};
        line[1] = (FlatVertex){color, game->tracer_end_x,
                               game->tracer_end_y, game->tracer_end_z};
        sceKernelDcacheWritebackRange(line, sizeof(line));
        sceGuDrawArray(GU_LINES,
                       GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                       2, 0, line);
    }

    if (game->impact_time > 0.0f) {
        const float radius = 0.045f + (1.0f - impact_alpha) * 0.045f;
        const unsigned int color = GU_COLOR(1.0f, 0.48f, 0.12f, impact_alpha);
        sparks[0] = (FlatVertex){color, game->impact_x - radius,
                                 game->impact_y, game->impact_z};
        sparks[1] = (FlatVertex){color, game->impact_x + radius,
                                 game->impact_y, game->impact_z};
        sparks[2] = (FlatVertex){color, game->impact_x,
                                 game->impact_y - radius, game->impact_z};
        sparks[3] = (FlatVertex){color, game->impact_x,
                                 game->impact_y + radius, game->impact_z};
        sparks[4] = (FlatVertex){color, game->impact_x,
                                 game->impact_y, game->impact_z - radius};
        sparks[5] = (FlatVertex){color, game->impact_x,
                                 game->impact_y, game->impact_z + radius};
        sceKernelDcacheWritebackRange(sparks, sizeof(sparks));
        sceGuDrawArray(GU_LINES,
                       GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                       6, 0, sparks);
    }

    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_DEPTH_TEST);
}

static const unsigned char *font_glyph(char ch)
{
    static const unsigned char glyphs[16][7] = {
        {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},
        {14,17,1,2,4,8,31},{30,1,1,14,1,1,30},
        {2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
        {6,8,16,30,17,17,14},{31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14},{14,17,17,15,1,2,12},
        {30,17,17,30,17,17,17},{30,17,17,30,16,16,16},
        {15,16,16,14,1,1,30},{0,0,0,0,0,0,0},
        {0,0,0,0,0,0,4},{0,4,4,31,4,4,0}
    };
    switch (ch) {
        case '0': return glyphs[0]; case '1': return glyphs[1];
        case '2': return glyphs[2]; case '3': return glyphs[3];
        case '4': return glyphs[4]; case '5': return glyphs[5];
        case '6': return glyphs[6]; case '7': return glyphs[7];
        case '8': return glyphs[8]; case '9': return glyphs[9];
        case 'F': return glyphs[10]; case 'P': return glyphs[11];
        case 'S': return glyphs[12]; case '.': return glyphs[14];
        case '+': return glyphs[15]; default: return glyphs[13];
    }
}

static unsigned int add_overlay_rect(unsigned int count, short x, short y,
                                     short width, short height, unsigned int color)
{
    if (count + 2 > 512) return count;
    overlay_vertices[count++] = (OverlayVertex){color,x,y,0};
    overlay_vertices[count++] = (OverlayVertex){color,(short)(x+width),
                                                (short)(y+height),0};
    return count;
}

static void draw_fps_overlay(float fps)
{
    char text[16];
    unsigned int count = 0, color;
    int x, i, row, col;
    int value = (int)(fps + 0.5f);

    if (value < 0) value = 0;
    if (value > 999) value = 999;
    snprintf(text,sizeof(text),"FPS %d",value);
    color = fps < 25.0f ? GU_COLOR(1.0f,0.30f,0.25f,1.0f) :
            (fps < 40.0f ? GU_COLOR(1.0f,0.82f,0.30f,1.0f) :
                           GU_COLOR(0.55f,1.0f,0.62f,1.0f));

    sceGuDisable(GU_FOG);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_ONE_MINUS_SRC_ALPHA,0,0);
    count = add_overlay_rect(count,8,8,86,22,GU_COLOR(0.025f,0.035f,0.045f,0.78f));

    x = 15;
    for (i = 0; text[i] != '\0'; ++i) {
        const unsigned char *glyph = font_glyph(text[i]);
        for (row = 0; row < 7; ++row) {
            for (col = 0; col < 5; ++col) {
                if (glyph[row] & (1U << (4-col)))
                    count = add_overlay_rect(count,(short)(x+col*2),
                        (short)(14+row*2),2,2,color);
            }
        }
        x += 12;
    }

    if (count)
        sceGuDrawArray(GU_SPRITES,
                       GU_COLOR_8888|GU_VERTEX_16BIT|GU_TRANSFORM_2D,
                       count,0,overlay_vertices);

    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_DEPTH_TEST);
}

int render_init(void)
{
    sceGuInit();
    sceGuStart(GU_DIRECT,display_list);
    sceGuDrawBuffer(GU_PSM_8888,(void *)0,BUFFER_WIDTH);
    sceGuDispBuffer(DISPLAY_WIDTH,DISPLAY_HEIGHT,(void *)0x88000,BUFFER_WIDTH);
    sceGuDepthBuffer((void *)0x110000,BUFFER_WIDTH);
    sceGuOffset(2048-(DISPLAY_WIDTH/2),2048-(DISPLAY_HEIGHT/2));
    sceGuViewport(2048,2048,DISPLAY_WIDTH,DISPLAY_HEIGHT);
    sceGuDepthRange(65535,0);
    sceGuScissor(0,0,DISPLAY_WIDTH,DISPLAY_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuDisable(GU_CULL_FACE);
    sceGuShadeModel(GU_SMOOTH);
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH,GU_SYNC_WHAT_DONE);
    sceGuDisplay(GU_DISPLAY_ON);

    build_render_geometry();
    allocate_animation_buffers();
    sceKernelDcacheWritebackAll();

    sceGuStart(GU_DIRECT,display_list);
    setup_directional_light();
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH,GU_SYNC_WHAT_DONE);
    return 0;
}

void render_frame(const Player *player, const GameCamera *camera, const GameState *game, float fps)
{
    ScePspFVector3 eye, target, up = {0.0f,1.0f,0.0f};
    const unsigned int sky = GU_COLOR(0.42f,0.66f,0.86f,1.0f);

    eye.x = camera->position_x;
    eye.y = camera->position_y;
    eye.z = camera->position_z;
    target.x = player->x + sinf(player->yaw)*0.10f;
    target.y = player->y +
               (player->movement_state == PLAYER_STATE_FALLEN ? 0.52f :
                (player->movement_state == PLAYER_STATE_GET_UP ? 0.76f : 1.02f));
    target.z = player->z + cosf(player->yaw)*0.10f;

    sceGuStart(GU_DIRECT,display_list);
    sceGuClearColor(sky);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT|GU_DEPTH_BUFFER_BIT);

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(camera->fov,16.0f/9.0f,0.10f,220.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumLookAt(&eye,&target,&up);

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    draw_skybox(&eye, &target);
    draw_flat_ground(player);
    draw_ramps(game);
    draw_barriers(game);
    setup_directional_light();
    if (!game->vehicle.occupied) {
        draw_contact_shadow(player);
        draw_trevor(player, fps);
    }
    draw_game_world(player, game);
    if (!game->vehicle.occupied) draw_muzzle_flash(player, game);
    draw_weapon_tracer(game);
    draw_fps_overlay(fps);
    draw_aim_overlay(game);

    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH,GU_SYNC_WHAT_DONE);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}

void render_shutdown(void)
{
    release_animation_buffers();
    sceGuTerm();
}
