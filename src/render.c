#include "render.h"

#include <math.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspdisplay.h>
#include <pspkernel.h>

#include "generated_model.h"
#include "animation.h"

#define DISPLAY_WIDTH 480
#define DISPLAY_HEIGHT 272
#define BUFFER_WIDTH 512
#define ANIMATION_UPDATE_INTERVAL 0.050f

static unsigned int __attribute__((aligned(16))) display_list[262144];
static GtaVertex *animated_mesh_vertices[GTA_MESH_COUNT];
static float last_animation_time = -1.0f;

typedef struct { float x, y, z; } FloorVertex;

static const FloorVertex floor_vertices[] __attribute__((aligned(16))) = {
    {-42.0f, 0.0f, -42.0f}, {-42.0f, 0.0f, 42.0f}, {42.0f, 0.0f, 42.0f},
    {-42.0f, 0.0f, -42.0f}, {42.0f, 0.0f, 42.0f}, {42.0f, 0.0f, -42.0f}
};

static FloorVertex grid_vertices[84 * 2] __attribute__((aligned(16)));

static void build_floor_grid(void)
{
    int i, count = 0;
    for (i = -40; i <= 40; i += 4) {
        grid_vertices[count++] = (FloorVertex){(float)i, 0.012f, -40.0f};
        grid_vertices[count++] = (FloorVertex){(float)i, 0.012f, 40.0f};
        grid_vertices[count++] = (FloorVertex){-40.0f, 0.012f, (float)i};
        grid_vertices[count++] = (FloorVertex){40.0f, 0.012f, (float)i};
    }
    sceKernelDcacheWritebackRange(grid_vertices, sizeof(grid_vertices));
    sceKernelDcacheWritebackRange((void *)floor_vertices, sizeof(floor_vertices));
}

static void draw_test_floor(void)
{
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);

    /* GUM's draw wrapper flushes projection/view/model matrices before drawing. */
    sceGuColor(GU_COLOR(0.20f, 0.28f, 0.21f, 1.0f));
    sceGumDrawArray(GU_TRIANGLES, GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    sizeof(floor_vertices) / sizeof(floor_vertices[0]),
                    0, floor_vertices);

    sceGuColor(GU_COLOR(0.52f, 0.61f, 0.50f, 1.0f));
    sceGumDrawArray(GU_LINES, GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    84, 0, grid_vertices);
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

static void update_animated_meshes(const Player *player)
{
    unsigned int i;
    const float elapsed = player->animation_time - last_animation_time;

    if (last_animation_time >= 0.0f &&
        elapsed >= 0.0f && elapsed < ANIMATION_UPDATE_INTERVAL) {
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

static void draw_trevor(const Player *player)
{
    unsigned int i;

    update_animated_meshes(player);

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

        /* GUM synchronizes its matrix stack before issuing the geometry. */
        sceGumDrawArray(GU_TRIANGLES,
                        GU_TEXTURE_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        mesh->vertex_count, 0, draw_vertices);
    }

    sceGuDisable(GU_TEXTURE_2D);
    sceGumPopMatrix();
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
    return 0;
}

void render_frame(const Player *player, const GameCamera *camera)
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
    sceGuDisable(GU_FOG);

    draw_test_floor();
    draw_trevor(player);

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
