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

#include "generated_model.h"
#include "animation.h"
#include "world.h"

#define DISPLAY_WIDTH 480
#define DISPLAY_HEIGHT 272
#define BUFFER_WIDTH 512

static unsigned int __attribute__((aligned(16))) display_list[262144];
static GtaVertex *animated_mesh_vertices[GTA_MESH_COUNT];
static float last_animation_time = -1.0f;

typedef struct { float x, y, z; } FloorVertex;
typedef struct { float nx, ny, nz, x, y, z; } CubeVertex;
typedef struct { float x, y, z; } ShadowVertex;
typedef struct __attribute__((aligned(16))) {
    unsigned int color;
    short x, y, z;
} OverlayVertex;

static const FloorVertex floor_vertices[] __attribute__((aligned(16))) = {
    {-42.0f, 0.0f, -42.0f}, {-42.0f, 0.0f, 42.0f}, {42.0f, 0.0f, 42.0f},
    {-42.0f, 0.0f, -42.0f}, {42.0f, 0.0f, 42.0f}, {42.0f, 0.0f, -42.0f}
};

static FloorVertex grid_vertices[84 * 2] __attribute__((aligned(16)));
static ShadowVertex shadow_vertices[14] __attribute__((aligned(16)));
static OverlayVertex overlay_vertices[512] __attribute__((aligned(16)));

/* Unit cube: flat face normals, two triangles per face. */
#define CV(nx,ny,nz,x,y,z) {nx,ny,nz,x,y,z}
static const CubeVertex cube_vertices[] __attribute__((aligned(16))) = {
    CV(0,0,1,-1,-1,1), CV(0,0,1,1,-1,1), CV(0,0,1,1,1,1),
    CV(0,0,1,-1,-1,1), CV(0,0,1,1,1,1), CV(0,0,1,-1,1,1),
    CV(0,0,-1,1,-1,-1), CV(0,0,-1,-1,-1,-1), CV(0,0,-1,-1,1,-1),
    CV(0,0,-1,1,-1,-1), CV(0,0,-1,-1,1,-1), CV(0,0,-1,1,1,-1),
    CV(1,0,0,1,-1,1), CV(1,0,0,1,-1,-1), CV(1,0,0,1,1,-1),
    CV(1,0,0,1,-1,1), CV(1,0,0,1,1,-1), CV(1,0,0,1,1,1),
    CV(-1,0,0,-1,-1,-1), CV(-1,0,0,-1,-1,1), CV(-1,0,0,-1,1,1),
    CV(-1,0,0,-1,-1,-1), CV(-1,0,0,-1,1,1), CV(-1,0,0,-1,1,-1),
    CV(0,1,0,-1,1,1), CV(0,1,0,1,1,1), CV(0,1,0,1,1,-1),
    CV(0,1,0,-1,1,1), CV(0,1,0,1,1,-1), CV(0,1,0,-1,1,-1),
    CV(0,-1,0,-1,-1,-1), CV(0,-1,0,1,-1,-1), CV(0,-1,0,1,-1,1),
    CV(0,-1,0,-1,-1,-1), CV(0,-1,0,1,-1,1), CV(0,-1,0,-1,-1,1)
};
#undef CV

static void build_floor_grid(void)
{
    int i, count = 0;
    for (i = -40; i <= 40; i += 4) {
        grid_vertices[count++] = (FloorVertex){(float)i, 0.012f, -40.0f};
        grid_vertices[count++] = (FloorVertex){(float)i, 0.012f, 40.0f};
        grid_vertices[count++] = (FloorVertex){-40.0f, 0.012f, (float)i};
        grid_vertices[count++] = (FloorVertex){40.0f, 0.012f, (float)i};
    }

    shadow_vertices[0] = (ShadowVertex){0.0f, 0.018f, 0.0f};
    for (i = 0; i < 13; ++i) {
        const float angle = (float)i * 6.28318530718f / 12.0f;
        shadow_vertices[i + 1] = (ShadowVertex){
            cosf(angle), 0.018f, sinf(angle)
        };
    }

    sceKernelDcacheWritebackRange(grid_vertices, sizeof(grid_vertices));
    sceKernelDcacheWritebackRange((void *)floor_vertices, sizeof(floor_vertices));
    sceKernelDcacheWritebackRange((void *)cube_vertices, sizeof(cube_vertices));
    sceKernelDcacheWritebackRange(shadow_vertices, sizeof(shadow_vertices));
}

static void draw_test_floor(void)
{
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);

    sceGuColor(GU_COLOR(0.20f, 0.26f, 0.20f, 1.0f));
    sceGumDrawArray(GU_TRIANGLES, GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    sizeof(floor_vertices) / sizeof(floor_vertices[0]),
                    0, floor_vertices);

    sceGuColor(GU_COLOR(0.38f, 0.45f, 0.36f, 1.0f));
    sceGumDrawArray(GU_LINES, GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    84, 0, grid_vertices);
}

static void setup_directional_light(void)
{
    ScePspFVector3 direction = {-0.35f, -1.0f, -0.28f};

    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &direction);
    sceGuLightColor(0, GU_LIGHT_DIFFUSE, GU_COLOR(0.95f, 0.88f, 0.78f, 1.0f));
    sceGuAmbient(GU_COLOR(0.42f, 0.46f, 0.54f, 1.0f));
    sceGuColorMaterial(GU_DIFFUSE | GU_AMBIENT);
    sceGuLightMode(GU_SINGLE_COLOR);
    sceGuEnable(GU_LIGHTING);
    sceGuEnable(GU_LIGHT0);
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
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuColor(GU_COLOR(0.015f, 0.020f, 0.025f, alpha));

    sceGumMatrixMode(GU_MODEL);
    sceGumPushMatrix();
    sceGumLoadIdentity();
    sceGumTranslate(&translation);
    sceGumScale(&scale);
    sceGumDrawArray(GU_TRIANGLE_FAN, GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    14, 0, shadow_vertices);
    sceGumPopMatrix();

    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_LIGHTING);
}

static void draw_collision_props(void)
{
    unsigned int i;

    sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_LIGHTING);

    for (i = 0; i < WORLD_COLLISION_BOX_COUNT; ++i) {
        const WorldBox *box = &world_collision_boxes[i];
        ScePspFVector3 translation = {
            (box->min_x + box->max_x) * 0.5f,
            (box->min_y + box->max_y) * 0.5f,
            (box->min_z + box->max_z) * 0.5f
        };
        ScePspFVector3 scale = {
            (box->max_x - box->min_x) * 0.5f,
            (box->max_y - box->min_y) * 0.5f,
            (box->max_z - box->min_z) * 0.5f
        };

        if (i == 0) sceGuColor(GU_COLOR(0.42f, 0.34f, 0.25f, 1.0f));
        else if (i == 1) sceGuColor(GU_COLOR(0.30f, 0.34f, 0.38f, 1.0f));
        else sceGuColor(GU_COLOR(0.38f, 0.39f, 0.31f, 1.0f));

        sceGumMatrixMode(GU_MODEL);
        sceGumPushMatrix();
        sceGumLoadIdentity();
        sceGumTranslate(&translation);
        sceGumScale(&scale);
        sceGumDrawArray(GU_TRIANGLES,
                        GU_NORMAL_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        sizeof(cube_vertices) / sizeof(cube_vertices[0]),
                        0, cube_vertices);
        sceGumPopMatrix();
    }
}

static void allocate_animation_buffers(void)
{
    unsigned int i;
    memset(animated_mesh_vertices, 0, sizeof(animated_mesh_vertices));

    for (i = 0; i < GTA_MESH_COUNT; ++i) {
        const size_t bytes = sizeof(GtaVertex) * gta_meshes[i].vertex_count;
        animated_mesh_vertices[i] = (GtaVertex *)memalign(16, bytes);
        if (animated_mesh_vertices[i] != 0) {
            memcpy(animated_mesh_vertices[i], gta_meshes[i].vertices, bytes);
            sceKernelDcacheWritebackRange(animated_mesh_vertices[i], bytes);
        }
    }
    last_animation_time = -1.0f;
}

static void release_animation_buffers(void)
{
    unsigned int i;
    for (i = 0; i < GTA_MESH_COUNT; ++i) {
        if (animated_mesh_vertices[i] != 0) {
            free(animated_mesh_vertices[i]);
            animated_mesh_vertices[i] = 0;
        }
    }
}

static void update_animated_meshes(const Player *player, float fps)
{
    unsigned int i;
    float interval = fps >= 42.0f ? 0.033f : (fps >= 25.0f ? 0.050f : 0.067f);
    const float elapsed = player->animation_time - last_animation_time;

    if (last_animation_time >= 0.0f &&
        elapsed >= 0.0f && elapsed < interval) {
        return;
    }

    for (i = 0; i < GTA_MESH_COUNT; ++i) {
        const GtaMesh *mesh = &gta_meshes[i];
        GtaVertex *animated = animated_mesh_vertices[i];

        if (animated == 0) continue;
        animation_deform_vertices(mesh->vertices, animated,
                                  mesh->vertex_count, player);
        sceKernelDcacheWritebackRange(animated,
                                      sizeof(GtaVertex) * mesh->vertex_count);
    }

    last_animation_time = player->animation_time;
}

static void draw_trevor(const Player *player, float fps)
{
    unsigned int i;

    update_animated_meshes(player, fps);

    sceGumMatrixMode(GU_MODEL);
    sceGumPushMatrix();
    sceGumLoadIdentity();

    {
        ScePspFVector3 translation = {player->x, player->y, player->z};
        ScePspFVector3 scale = {1.0f, 1.0f, 1.0f};
        sceGumTranslate(&translation);
        sceGumRotateY(player->yaw);
        if (!player->grounded) {
            scale.y = 1.012f;
            scale.x = 0.996f;
            scale.z = 0.996f;
        }
        sceGumScale(&scale);
    }

    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_5650, 0, 0, GU_FALSE);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_REPEAT, GU_REPEAT);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGB);
    sceGuColor(0xFFFFFFFF);

    for (i = 0; i < GTA_MESH_COUNT; ++i) {
        const GtaMesh *mesh = &gta_meshes[i];
        const GtaVertex *draw_vertices = mesh->vertices;
        GtaVertex *animated = animated_mesh_vertices[i];

        if (animated != 0) draw_vertices = animated;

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
                        mesh->vertex_count, 0, draw_vertices);
    }

    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGumPopMatrix();
}

static const unsigned char *font_glyph(char ch)
{
    static const unsigned char glyphs[16][7] = {
        {14,17,19,21,25,17,14}, /* 0 */
        {4,12,4,4,4,4,14},      /* 1 */
        {14,17,1,2,4,8,31},     /* 2 */
        {30,1,1,14,1,1,30},     /* 3 */
        {2,6,10,18,31,2,2},     /* 4 */
        {31,16,16,30,1,1,30},   /* 5 */
        {6,8,16,30,17,17,14},   /* 6 */
        {31,1,2,4,8,8,8},       /* 7 */
        {14,17,17,14,17,17,14}, /* 8 */
        {14,17,17,15,1,2,12},   /* 9 */
        {30,17,17,30,17,17,17}, /* F */
        {30,17,17,30,16,16,16}, /* P */
        {15,16,16,14,1,1,30},   /* S */
        {0,0,0,0,0,0,0},        /* space */
        {0,0,0,0,0,0,4},        /* period */
        {0,4,4,31,4,4,0}        /* plus */
    };

    switch (ch) {
        case '0': return glyphs[0];
        case '1': return glyphs[1];
        case '2': return glyphs[2];
        case '3': return glyphs[3];
        case '4': return glyphs[4];
        case '5': return glyphs[5];
        case '6': return glyphs[6];
        case '7': return glyphs[7];
        case '8': return glyphs[8];
        case '9': return glyphs[9];
        case 'F': return glyphs[10];
        case 'P': return glyphs[11];
        case 'S': return glyphs[12];
        case '.': return glyphs[14];
        case '+': return glyphs[15];
        default: return glyphs[13];
    }
}

static unsigned int add_overlay_rect(unsigned int count, short x, short y,
                                     short width, short height, unsigned int color)
{
    if (count + 2 > 512) return count;
    overlay_vertices[count++] = (OverlayVertex){color, x, y, 0};
    overlay_vertices[count++] = (OverlayVertex){color, (short)(x + width),
                                                (short)(y + height), 0};
    return count;
}

static void draw_fps_overlay(float fps)
{
    char text[16];
    unsigned int count = 0;
    unsigned int color;
    int x, i, row, col;
    int value = (int)(fps + 0.5f);

    if (value < 0) value = 0;
    if (value > 999) value = 999;
    snprintf(text, sizeof(text), "FPS %d", value);

    color = fps < 25.0f ? GU_COLOR(1.0f, 0.30f, 0.25f, 1.0f) :
            (fps < 40.0f ? GU_COLOR(1.0f, 0.82f, 0.30f, 1.0f) :
                           GU_COLOR(0.55f, 1.0f, 0.62f, 1.0f));

    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);

    count = add_overlay_rect(count, 8, 8, 86, 22,
                             GU_COLOR(0.025f, 0.035f, 0.045f, 0.78f));

    x = 15;
    for (i = 0; text[i] != '\0'; ++i) {
        const unsigned char *glyph = font_glyph(text[i]);
        for (row = 0; row < 7; ++row) {
            for (col = 0; col < 5; ++col) {
                if (glyph[row] & (1U << (4 - col))) {
                    count = add_overlay_rect(count,
                        (short)(x + col * 2), (short)(14 + row * 2),
                        2, 2, color);
                }
            }
        }
        x += 12;
    }

    if (count > 0) {
        sceGuDrawArray(GU_SPRITES,
                       GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D,
                       count, 0, overlay_vertices);
    }

    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_DEPTH_TEST);
}

int render_init(void)
{
    sceGuInit();
    sceGuStart(GU_DIRECT, display_list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, BUFFER_WIDTH);
    sceGuDispBuffer(DISPLAY_WIDTH, DISPLAY_HEIGHT, (void *)0x88000, BUFFER_WIDTH);
    sceGuDepthBuffer((void *)0x110000, BUFFER_WIDTH);
    sceGuOffset(2048 - (DISPLAY_WIDTH / 2), 2048 - (DISPLAY_HEIGHT / 2));
    sceGuViewport(2048, 2048, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuDisable(GU_CULL_FACE);
    sceGuShadeModel(GU_SMOOTH);
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    sceGuDisplay(GU_DISPLAY_ON);

    build_floor_grid();
    allocate_animation_buffers();
    sceKernelDcacheWritebackAll();

    sceGuStart(GU_DIRECT, display_list);
    setup_directional_light();
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    return 0;
}

void render_frame(const Player *player, const GameCamera *camera, float fps)
{
    ScePspFVector3 eye, target, up = {0.0f, 1.0f, 0.0f};

    eye.x = camera->position_x;
    eye.y = camera->position_y;
    eye.z = camera->position_z;
    target.x = player->x + sinf(player->yaw) * 0.10f;
    target.y = player->y + 1.02f;
    target.z = player->z + cosf(player->yaw) * 0.10f;

    sceGuStart(GU_DIRECT, display_list);
    sceGuClearColor(GU_COLOR(0.28f, 0.37f, 0.42f, 1.0f));
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(camera->fov, 16.0f / 9.0f, 0.10f, 120.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumLookAt(&eye, &target, &up);

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    draw_test_floor();
    draw_collision_props();
    draw_contact_shadow(player);
    setup_directional_light();
    draw_trevor(player, fps);
    draw_fps_overlay(fps);

    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}

void render_shutdown(void)
{
    release_animation_buffers();
    sceGuTerm();
}
