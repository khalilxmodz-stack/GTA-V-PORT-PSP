#include "render.h"
#include <math.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspdisplay.h>
#include "generated_model.h"
#define DISPLAY_WIDTH 480
#define DISPLAY_HEIGHT 272
#define BUFFER_WIDTH 512
static unsigned int __attribute__((aligned(16))) display_list[262144];
typedef struct { float x, y, z; } FloorVertex;
static const FloorVertex floor_vertices[] = {
    {-42.0f, 0.0f, -42.0f}, {-42.0f, 0.0f, 42.0f}, {42.0f, 0.0f, 42.0f},
    {-42.0f, 0.0f, -42.0f}, {42.0f, 0.0f, 42.0f}, {42.0f, 0.0f, -42.0f}
};
static FloorVertex grid_vertices[84 * 2];
static void build_floor_grid(void)
{
    int i, count = 0;
    for (i = -40; i <= 40; i += 4) {
        grid_vertices[count++] = (FloorVertex){(float)i, 0.012f, -40.0f};
        grid_vertices[count++] = (FloorVertex){(float)i, 0.012f, 40.0f};
        grid_vertices[count++] = (FloorVertex){-40.0f, 0.012f, (float)i};
        grid_vertices[count++] = (FloorVertex){40.0f, 0.012f, (float)i};
    }
}
static void draw_test_floor(void)
{
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuColor(GU_COLOR(0.20f, 0.28f, 0.21f, 1.0f));
    sceGuDrawArray(GU_TRIANGLES, GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                   sizeof(floor_vertices) / sizeof(floor_vertices[0]), 0, floor_vertices);
    sceGuColor(GU_COLOR(0.34f, 0.42f, 0.34f, 1.0f));
    sceGuDrawArray(GU_LINES, GU_VERTEX_32BITF | GU_TRANSFORM_3D, 84, 0, grid_vertices);
}
static void draw_trevor(const Player *player)
{
    unsigned int i;
    float bob = 0.0f, lean = 0.0f;
    ScePspFVector3 translation;
    ScePspFVector3 scale = {1.0f, 1.0f, 1.0f};
    if (player->movement_state == 0) {
        bob = sinf(player->animation_time * 1.8f) * 0.008f;
    } else if (player->movement_state == 1) {
        bob = fabsf(sinf(player->animation_time)) * 0.035f;
        lean = 0.025f;
    } else if (player->movement_state == 2) {
        bob = fabsf(sinf(player->animation_time)) * 0.060f;
        lean = 0.075f;
    } else {
        lean = -0.025f;
    }
    translation.x = player->x;
    translation.y = player->y + bob;
    translation.z = player->z;
    sceGumMatrixMode(GU_MODEL);
    sceGumPushMatrix();
    sceGumLoadIdentity();
    sceGumTranslate(&translation);
    sceGumRotateY(player->yaw);
    sceGumRotateX(lean);
    if (!player->grounded) {
        scale.y = 1.025f;
        scale.x = 0.985f;
        scale.z = 0.985f;
    }
    sceGumScale(&scale);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_5650, 0, 0, GU_FALSE);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_REPEAT, GU_REPEAT);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGB);
    sceGuColor(0xFFFFFFFF);
    for (i = 0; i < GTA_MESH_COUNT; ++i) {
        const GtaMesh *mesh = &gta_meshes[i];
        if (mesh->texture != 0) {
            sceGuEnable(GU_TEXTURE_2D);
            sceGuTexImage(0, mesh->texture->width, mesh->texture->height,
                          mesh->texture->width, mesh->texture->pixels);
            sceGuTexFlush();
        } else {
            sceGuDisable(GU_TEXTURE_2D);
        }
        sceGuDrawArray(GU_TRIANGLES,
                       GU_TEXTURE_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                       mesh->vertex_count, 0, mesh->vertices);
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
    sceGuSync(0, 0);
    sceGuDisplay(GU_DISPLAY_ON);
    build_floor_grid();
    return 0;
}
void render_frame(const Player *player, const GameCamera *camera)
{
    ScePspFVector3 eye, target, up = {0.0f, 1.0f, 0.0f};
    eye.x = player->x + sinf(camera->yaw) * camera->distance;
    eye.y = player->y + camera->height;
    eye.z = player->z - cosf(camera->yaw) * camera->distance;
    target.x = player->x;
    target.y = player->y + 0.92f;
    target.z = player->z;
    sceGuStart(GU_DIRECT, display_list);
    sceGuClearColor(GU_COLOR(0.28f, 0.37f, 0.42f, 1.0f));
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(58.0f, 16.0f / 9.0f, 0.10f, 120.0f);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumLookAt(&eye, &target, &up);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuDisable(GU_FOG);
    draw_test_floor();
    draw_trevor(player);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}
void render_shutdown(void)
{
    sceGuTerm();
}
