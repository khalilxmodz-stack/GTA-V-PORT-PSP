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
#define MAX_NEAR_BUILDING_VERTICES (WORLD_MAX_BUILDINGS * 192)
#define MAX_MID_BUILDING_VERTICES (WORLD_MAX_BUILDINGS * 30)
#define MAX_FAR_BUILDING_VERTICES (WORLD_MAX_BUILDINGS * 6)

static unsigned int __attribute__((aligned(16))) display_list[262144];
static GtaVertex *animated_mesh_vertices[GTA_MESH_COUNT];
static float last_animation_time = -1.0f;

typedef struct {
    unsigned int color;
    float nx, ny, nz;
    float x, y, z;
} CityVertex;

typedef struct {
    unsigned int color;
    float x, y, z;
} LampVertex;

typedef struct { float x, y, z; } ShadowVertex;
typedef struct {
    unsigned int color;
    short x, y, z;
} OverlayVertex;

static CityVertex near_building_vertices[MAX_NEAR_BUILDING_VERTICES]
    __attribute__((aligned(16)));
static CityVertex mid_building_vertices[MAX_MID_BUILDING_VERTICES]
    __attribute__((aligned(16)));
static CityVertex far_building_vertices[MAX_FAR_BUILDING_VERTICES]
    __attribute__((aligned(16)));
static LampVertex lamp_line_vertices[WORLD_MAX_LAMPS * 4]
    __attribute__((aligned(16)));
static WorldSurfaceVertex lamp_glow_vertices[WORLD_MAX_LAMPS * 6]
    __attribute__((aligned(16)));
static ShadowVertex shadow_vertices[14] __attribute__((aligned(16)));
static OverlayVertex overlay_vertices[512] __attribute__((aligned(16)));

static unsigned int near_count;
static unsigned int mid_count;
static unsigned int far_count;
static unsigned int lamp_line_count;
static unsigned int lamp_glow_count;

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

static void add_city_vertex(CityVertex *buffer, unsigned int *count,
                            float nx, float ny, float nz,
                            float x, float y, float z, unsigned int color,
                            unsigned int capacity)
{
    if (*count >= capacity) return;
    buffer[*count].color = color;
    buffer[*count].nx = nx;
    buffer[*count].ny = ny;
    buffer[*count].nz = nz;
    buffer[*count].x = x;
    buffer[*count].y = y;
    buffer[*count].z = z;
    ++(*count);
}

static void add_city_quad(CityVertex *buffer, unsigned int *count,
                          unsigned int capacity,
                          const float p0[3], const float p1[3],
                          const float p2[3], const float p3[3],
                          float nx, float ny, float nz, unsigned int color)
{
    add_city_vertex(buffer, count, nx, ny, nz, p0[0], p0[1], p0[2], color, capacity);
    add_city_vertex(buffer, count, nx, ny, nz, p1[0], p1[1], p1[2], color, capacity);
    add_city_vertex(buffer, count, nx, ny, nz, p2[0], p2[1], p2[2], color, capacity);
    add_city_vertex(buffer, count, nx, ny, nz, p0[0], p0[1], p0[2], color, capacity);
    add_city_vertex(buffer, count, nx, ny, nz, p2[0], p2[1], p2[2], color, capacity);
    add_city_vertex(buffer, count, nx, ny, nz, p3[0], p3[1], p3[2], color, capacity);
}

static void add_building_box(CityVertex *buffer, unsigned int *count,
                             unsigned int capacity,
                             const WorldBuilding *building, int include_bottom)
{
    const WorldBox *b = &building->bounds;
    const float x0 = b->min_x, x1 = b->max_x;
    const float y0 = b->min_y, y1 = b->max_y;
    const float z0 = b->min_z, z1 = b->max_z;
    const float front0[3] = {x0,y0,z0}, front1[3] = {x1,y0,z0};
    const float front2[3] = {x1,y1,z0}, front3[3] = {x0,y1,z0};
    const float back0[3] = {x1,y0,z1}, back1[3] = {x0,y0,z1};
    const float back2[3] = {x0,y1,z1}, back3[3] = {x1,y1,z1};
    const float right0[3] = {x1,y0,z0}, right1[3] = {x1,y0,z1};
    const float right2[3] = {x1,y1,z1}, right3[3] = {x1,y1,z0};
    const float left0[3] = {x0,y0,z1}, left1[3] = {x0,y0,z0};
    const float left2[3] = {x0,y1,z0}, left3[3] = {x0,y1,z1};
    const float top0[3] = {x0,y1,z1}, top1[3] = {x0,y1,z0};
    const float top2[3] = {x1,y1,z0}, top3[3] = {x1,y1,z1};
    const float bottom0[3] = {x0,y0,z0}, bottom1[3] = {x0,y0,z1};
    const float bottom2[3] = {x1,y0,z1}, bottom3[3] = {x1,y0,z0};

    add_city_quad(buffer,count,capacity,front0,front1,front2,front3,
                  0,0,-1,building->wall_color);
    add_city_quad(buffer,count,capacity,right0,right1,right2,right3,
                  1,0,0,building->side_color);
    add_city_quad(buffer,count,capacity,back0,back1,back2,back3,
                  0,0,1,building->side_color);
    add_city_quad(buffer,count,capacity,left0,left1,left2,left3,
                  -1,0,0,building->wall_color);
    add_city_quad(buffer,count,capacity,top0,top1,top2,top3,
                  0,1,0,building->roof_color);

    if (include_bottom) {
        add_city_quad(buffer,count,capacity,bottom0,bottom1,bottom2,bottom3,
                      0,-1,0,building->roof_color);
    }
}

static void add_building_windows(CityVertex *buffer, unsigned int *count,
                                 unsigned int capacity,
                                 const WorldBuilding *building)
{
    const WorldBox *b = &building->bounds;
    int rows = (int)(building->height / 4.0f);
    int row, col;

    if (rows < 1) rows = 1;
    if (rows > 5) rows = 5;

    for (row = 0; row < rows; ++row) {
        for (col = 0; col < 3; ++col) {
            const float spacing = building->width / 4.0f;
            const float cx = b->min_x + spacing * (float)(col + 1);
            const float y0 = 2.1f + (float)row * 3.25f;
            const float y1 = y0 + 1.25f;
            const float z = b->min_z - 0.025f;
            const float p0[3] = {cx-0.52f,y0,z};
            const float p1[3] = {cx+0.52f,y0,z};
            const float p2[3] = {cx+0.52f,y1,z};
            const float p3[3] = {cx-0.52f,y1,z};
            add_city_quad(buffer,count,capacity,p0,p1,p2,p3,
                          0,0,-1,building->window_color);
        }
    }

    for (row = 0; row < rows; ++row) {
        for (col = 0; col < 2; ++col) {
            const float spacing = building->depth / 3.0f;
            const float cz = b->min_z + spacing * (float)(col + 1);
            const float y0 = 2.1f + (float)row * 3.25f;
            const float y1 = y0 + 1.25f;
            const float x = b->max_x + 0.025f;
            const float p0[3] = {x,y0,cz+0.48f};
            const float p1[3] = {x,y0,cz-0.48f};
            const float p2[3] = {x,y1,cz-0.48f};
            const float p3[3] = {x,y1,cz+0.48f};
            add_city_quad(buffer,count,capacity,p0,p1,p2,p3,
                          1,0,0,building->window_color);
        }
    }
}

static int building_in_frustum(const WorldBuilding *building,
                               const GameCamera *camera,
                               float *distance_out)
{
    const float dx = building->center_x - camera->position_x;
    const float dz = building->center_z - camera->position_z;
    const float distance_squared = dx*dx + dz*dz;
    const float distance = sqrtf(distance_squared);
    const float radius = sqrtf(building->width * building->width +
                               building->depth * building->depth) * 0.5f + 2.0f;
    const float forward_x = -sinf(camera->yaw);
    const float forward_z = cosf(camera->yaw);
    const float forward_dot = dx * forward_x + dz * forward_z;

    *distance_out = distance;
    if (distance - radius > 178.0f) return 0;
    if (forward_dot + radius < distance * 0.38f) return 0;
    return 1;
}

static void add_far_building_billboard(const WorldBuilding *building,
                                       const GameCamera *camera)
{
    const float right_x = cosf(camera->yaw);
    const float right_z = sinf(camera->yaw);
    const float half_width = fmaxf(building->width,building->depth) * 0.62f;
    const float x0 = building->center_x - right_x * half_width;
    const float z0 = building->center_z - right_z * half_width;
    const float x1 = building->center_x + right_x * half_width;
    const float z1 = building->center_z + right_z * half_width;
    const float p0[3] = {x0,0.0f,z0};
    const float p1[3] = {x1,0.0f,z1};
    const float p2[3] = {x1,building->height,z1};
    const float p3[3] = {x0,building->height,z0};
    const float nx = sinf(camera->yaw);
    const float nz = -cosf(camera->yaw);

    add_city_quad(far_building_vertices,&far_count,
                  MAX_FAR_BUILDING_VERTICES,p0,p1,p2,p3,
                  nx,0,nz,building->side_color);
}

static void build_visible_city(const GameCamera *camera)
{
    unsigned int i;
    near_count = mid_count = far_count = 0;

    for (i = 0; i < world_building_count(); ++i) {
        const WorldBuilding *building = world_building(i);
        float distance;

        if (building == 0 || !building_in_frustum(building,camera,&distance))
            continue;

        if (distance < 62.0f) {
            add_building_box(near_building_vertices,&near_count,
                             MAX_NEAR_BUILDING_VERTICES,building,1);
            add_building_windows(near_building_vertices,&near_count,
                                 MAX_NEAR_BUILDING_VERTICES,building);
        } else if (distance < 118.0f) {
            add_building_box(mid_building_vertices,&mid_count,
                             MAX_MID_BUILDING_VERTICES,building,0);
        } else {
            add_far_building_billboard(building,camera);
        }
    }

    if (near_count)
        sceKernelDcacheWritebackRange(near_building_vertices,
                                      near_count * sizeof(CityVertex));
    if (mid_count)
        sceKernelDcacheWritebackRange(mid_building_vertices,
                                      mid_count * sizeof(CityVertex));
    if (far_count)
        sceKernelDcacheWritebackRange(far_building_vertices,
                                      far_count * sizeof(CityVertex));
}

static void draw_city_buildings(void)
{
    const int vertex_type = GU_COLOR_8888 | GU_NORMAL_32BITF |
                            GU_VERTEX_32BITF | GU_TRANSFORM_3D;

    sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_LIGHTING);

    if (near_count)
        sceGumDrawArray(GU_TRIANGLES,vertex_type,near_count,0,near_building_vertices);
    if (mid_count)
        sceGumDrawArray(GU_TRIANGLES,vertex_type,mid_count,0,mid_building_vertices);
    if (far_count)
        sceGumDrawArray(GU_TRIANGLES,vertex_type,far_count,0,far_building_vertices);
}

static void build_visible_lamps(const GameCamera *camera)
{
    unsigned int i;
    lamp_line_count = lamp_glow_count = 0;

    for (i = 0; i < world_lamp_count(); ++i) {
        const WorldLamp *lamp = world_lamp(i);
        const float dx = lamp->x - camera->position_x;
        const float dz = lamp->z - camera->position_z;
        const float distance = sqrtf(dx*dx + dz*dz);
        const float forward_x = -sinf(camera->yaw);
        const float forward_z = cosf(camera->yaw);
        const float dot = dx*forward_x + dz*forward_z;
        const unsigned int metal = GU_COLOR(0.12f,0.14f,0.16f,1.0f);
        const unsigned int glow = GU_COLOR(1.0f,0.80f,0.38f,1.0f);

        if (distance > 100.0f || dot + 3.0f < distance * 0.32f) continue;

        lamp_line_vertices[lamp_line_count++] = (LampVertex){metal,lamp->x,0.04f,lamp->z};
        lamp_line_vertices[lamp_line_count++] = (LampVertex){metal,lamp->x,lamp->height,lamp->z};
        lamp_line_vertices[lamp_line_count++] = (LampVertex){metal,lamp->x,lamp->height,lamp->z};
        lamp_line_vertices[lamp_line_count++] = (LampVertex){metal,lamp->x+1.0f,lamp->height-0.25f,lamp->z};

        {
            const float x = lamp->x + 0.88f;
            const float z = lamp->z;
            const float y = lamp->height - 0.25f;
            const float p[4][3] = {
                {x-0.24f,y,z-0.18f}, {x-0.24f,y,z+0.18f},
                {x+0.24f,y,z+0.18f}, {x+0.24f,y,z-0.18f}
            };
            const unsigned int order[6] = {0,1,2,0,2,3};
            int k;
            for (k = 0; k < 6; ++k) {
                const int v = (int)order[k];
                lamp_glow_vertices[lamp_glow_count++] =
                    (WorldSurfaceVertex){glow,p[v][0],p[v][1],p[v][2]};
            }
        }
    }

    if (lamp_line_count)
        sceKernelDcacheWritebackRange(lamp_line_vertices,
                                     lamp_line_count * sizeof(LampVertex));
    if (lamp_glow_count)
        sceKernelDcacheWritebackRange(lamp_glow_vertices,
                                     lamp_glow_count * sizeof(WorldSurfaceVertex));
}

static void draw_city_ground(void)
{
    const WorldSurfaceVertex *vertices = world_surface_vertices();
    const unsigned int count = world_surface_vertex_count();

    if (count == 0) return;
    if (world_take_geometry_dirty()) {
        sceKernelDcacheWritebackRange((void *)vertices,
                                      count * sizeof(WorldSurfaceVertex));
    }

    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGumDrawArray(GU_TRIANGLES,
                    GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    count,0,vertices);
}

static void draw_city_lamps(void)
{
    if (lamp_line_count) {
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDisable(GU_LIGHTING);
        sceGumDrawArray(GU_LINES,
                        GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        lamp_line_count,0,lamp_line_vertices);
    }

    if (lamp_glow_count) {
        sceGuDisable(GU_DEPTH_TEST);
        sceGuEnable(GU_BLEND);
        sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_ONE_MINUS_SRC_ALPHA,0,0);
        sceGumDrawArray(GU_TRIANGLES,
                        GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        lamp_glow_count,0,lamp_glow_vertices);
        sceGuDisable(GU_BLEND);
        sceGuEnable(GU_DEPTH_TEST);
    }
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
    unsigned int i;
    memset(animated_mesh_vertices,0,sizeof(animated_mesh_vertices));

    for (i = 0; i < GTA_MESH_COUNT; ++i) {
        const size_t bytes = sizeof(GtaVertex) * gta_meshes[i].vertex_count;
        animated_mesh_vertices[i] = (GtaVertex *)memalign(16,bytes);
        if (animated_mesh_vertices[i] != 0) {
            memcpy(animated_mesh_vertices[i],gta_meshes[i].vertices,bytes);
            sceKernelDcacheWritebackRange(animated_mesh_vertices[i],bytes);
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

    if (last_animation_time >= 0.0f && elapsed >= 0.0f && elapsed < interval)
        return;

    for (i = 0; i < GTA_MESH_COUNT; ++i) {
        const GtaMesh *mesh = &gta_meshes[i];
        GtaVertex *animated = animated_mesh_vertices[i];
        if (animated == 0) continue;
        animation_deform_vertices(mesh->vertices,animated,mesh->vertex_count,player);
        sceKernelDcacheWritebackRange(animated,sizeof(GtaVertex)*mesh->vertex_count);
    }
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
    sceGuTexMode(GU_PSM_5650,0,0,GU_FALSE);
    sceGuTexFilter(GU_NEAREST,GU_NEAREST);
    sceGuTexWrap(GU_REPEAT,GU_REPEAT);
    sceGuTexFunc(GU_TFX_MODULATE,GU_TCC_RGB);
    sceGuColor(0xFFFFFFFF);
    sceGuEnable(GU_LIGHTING);

    for (i = 0; i < GTA_MESH_COUNT; ++i) {
        const GtaMesh *mesh = &gta_meshes[i];
        const GtaVertex *draw_vertices = mesh->vertices;
        GtaVertex *animated = animated_mesh_vertices[i];
        if (animated != 0) draw_vertices = animated;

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
                        mesh->vertex_count,0,draw_vertices);
    }

    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGumPopMatrix();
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

void render_frame(const Player *player, const GameCamera *camera, float fps)
{
    ScePspFVector3 eye, target, up = {0.0f,1.0f,0.0f};
    const unsigned int sky = GU_COLOR(0.42f,0.66f,0.86f,1.0f);

    eye.x = camera->position_x;
    eye.y = camera->position_y;
    eye.z = camera->position_z;
    target.x = player->x + sinf(player->yaw)*0.10f;
    target.y = player->y + 1.02f;
    target.z = player->z + cosf(player->yaw)*0.10f;

    world_update(player->x,player->z);
    build_visible_city(camera);
    build_visible_lamps(camera);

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

    /* Fog fades the far blocks into the blue sky/horizon without a skybox pass. */
    sceGuFog(105.0f,190.0f,sky);
    sceGuEnable(GU_FOG);

    draw_city_ground();
    setup_directional_light();
    draw_city_buildings();
    draw_city_lamps();
    draw_contact_shadow(player);
    draw_trevor(player,fps);
    draw_fps_overlay(fps);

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
