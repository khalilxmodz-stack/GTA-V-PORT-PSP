#include "world.h"

#include <math.h>
#include <string.h>
#include <pspgu.h>
#include <pspkernel.h>

typedef struct {
    int sector_x, sector_z;
    int valid;
    WorldBuilding buildings[WORLD_BUILDINGS_PER_SECTOR];
    WorldLamp lamps[WORLD_LAMPS_PER_SECTOR];
} WorldSector;

static WorldSector sectors[WORLD_SECTOR_COUNT];
static WorldSurfaceVertex surface_vertices[WORLD_MAX_SURFACE_VERTICES];
static unsigned int surface_count;
static int center_sector_x;
static int center_sector_z;
static int initialized;
static int geometry_dirty;

static unsigned int mix_hash(unsigned int value)
{
    value ^= value >> 16;
    value *= 0x7feb352dU;
    value ^= value >> 15;
    value *= 0x846ca68bU;
    value ^= value >> 16;
    return value;
}

static unsigned int sector_hash(int x, int z, unsigned int salt)
{
    unsigned int value = (unsigned int)x * 0x9e3779b9U;
    value ^= (unsigned int)z * 0x85ebca6bU;
    value ^= salt * 0xc2b2ae35U;
    return mix_hash(value);
}

static float sector_world(int sector)
{
    return (float)sector * WORLD_SECTOR_SIZE;
}

static void add_quad(float x0, float z0, float x1, float z1,
                     float y, unsigned int color)
{
    static const unsigned int order[6] = {0, 1, 2, 0, 2, 3};
    const float positions[4][3] = {
        {x0, y, z0}, {x0, y, z1}, {x1, y, z1}, {x1, y, z0}
    };
    unsigned int i;

    if (surface_count + 6 > WORLD_MAX_SURFACE_VERTICES) return;

    for (i = 0; i < 6; ++i) {
        const unsigned int vertex = order[i];
        surface_vertices[surface_count++] = (WorldSurfaceVertex){
            color, positions[vertex][0], positions[vertex][1], positions[vertex][2]
        };
    }
}

static void build_sector_ground(int sx, int sz)
{
    const float center_x = sector_world(sx);
    const float center_z = sector_world(sz);
    const float x0 = center_x - WORLD_SECTOR_SIZE * 0.5f;
    const float x1 = center_x + WORLD_SECTOR_SIZE * 0.5f;
    const float z0 = center_z - WORLD_SECTOR_SIZE * 0.5f;
    const float z1 = center_z + WORLD_SECTOR_SIZE * 0.5f;
    const float half_road = 5.0f;
    const float walk_inner = 5.15f;
    const float walk_outer = 6.55f;
    const unsigned int grass = GU_COLOR(0.18f, 0.29f, 0.18f, 1.0f);
    const unsigned int asphalt = GU_COLOR(0.105f, 0.115f, 0.12f, 1.0f);
    const unsigned int sidewalk = GU_COLOR(0.48f, 0.48f, 0.45f, 1.0f);
    const unsigned int lane = GU_COLOR(0.88f, 0.72f, 0.27f, 1.0f);
    int offset;

    /* Large grass/terrain tile, two intersecting asphalt streets. */
    add_quad(x0, z0, x1, z1, -0.035f, grass);
    add_quad(x0, center_z - half_road, x1, center_z + half_road, 0.004f, asphalt);
    add_quad(center_x - half_road, z0, center_x + half_road, z1, 0.005f, asphalt);

    /* Raised pale sidewalks alongside both roads. */
    add_quad(x0, center_z + walk_inner, x1, center_z + walk_outer, 0.025f, sidewalk);
    add_quad(x0, center_z - walk_outer, x1, center_z - walk_inner, 0.025f, sidewalk);
    add_quad(center_x + walk_inner, z0, center_x + walk_outer, z1, 0.026f, sidewalk);
    add_quad(center_x - walk_outer, z0, center_x - walk_inner, z1, 0.026f, sidewalk);

    /* Broken centre lines: a handful of cheap quads instead of a road texture. */
    for (offset = -28; offset <= 28; offset += 8) {
        add_quad(center_x + (float)offset - 2.0f, center_z - 0.075f,
                 center_x + (float)offset + 2.0f, center_z + 0.075f,
                 0.012f, lane);
        add_quad(center_x - 0.075f, center_z + (float)offset - 2.0f,
                 center_x + 0.075f, center_z + (float)offset + 2.0f,
                 0.013f, lane);
    }
}

static void build_building(WorldBuilding *building, int sx, int sz,
                           int quadrant_x, int quadrant_z)
{
    const float center_x = sector_world(sx) + (quadrant_x ? 18.0f : -18.0f);
    const float center_z = sector_world(sz) + (quadrant_z ? 18.0f : -18.0f);
    const unsigned int seed = sector_hash(sx, sz,
                              (unsigned int)(quadrant_x * 2 + quadrant_z + 1));
    const float width = 10.0f + (float)(seed % 5U);
    const float depth = 10.0f + (float)((seed >> 5) % 5U);
    const float height = 8.0f + (float)((seed >> 10) % 19U);
    static const unsigned int palettes[8] = {
        GU_COLOR(0.62f,0.54f,0.43f,1.0f), GU_COLOR(0.48f,0.51f,0.54f,1.0f),
        GU_COLOR(0.68f,0.62f,0.50f,1.0f), GU_COLOR(0.43f,0.46f,0.43f,1.0f),
        GU_COLOR(0.60f,0.48f,0.39f,1.0f), GU_COLOR(0.52f,0.55f,0.58f,1.0f),
        GU_COLOR(0.66f,0.64f,0.57f,1.0f), GU_COLOR(0.45f,0.49f,0.48f,1.0f)
    };
    const unsigned int wall = palettes[(seed >> 16) & 7U];

    building->center_x = center_x;
    building->center_z = center_z;
    building->width = width;
    building->depth = depth;
    building->height = height;
    building->bounds.min_x = center_x - width * 0.5f;
    building->bounds.max_x = center_x + width * 0.5f;
    building->bounds.min_y = 0.0f;
    building->bounds.max_y = height;
    building->bounds.min_z = center_z - depth * 0.5f;
    building->bounds.max_z = center_z + depth * 0.5f;
    building->wall_color = wall;
    building->side_color = GU_COLOR(0.34f, 0.36f, 0.37f, 1.0f);
    building->roof_color = GU_COLOR(0.31f, 0.33f, 0.34f, 1.0f);
    building->window_color = GU_COLOR(0.075f, 0.13f, 0.18f, 1.0f);
}

static void build_sector(WorldSector *sector, int sx, int sz)
{
    int qx, qz;

    sector->sector_x = sx;
    sector->sector_z = sz;
    sector->valid = 1;

    for (qz = 0; qz < 2; ++qz) {
        for (qx = 0; qx < 2; ++qx) {
            build_building(&sector->buildings[qz * 2 + qx], sx, sz, qx, qz);
        }
    }

    sector->lamps[0].x = sector_world(sx) - 7.3f;
    sector->lamps[0].z = sector_world(sz) - 7.3f;
    sector->lamps[0].height = 7.0f;
    sector->lamps[1].x = sector_world(sx) + 7.3f;
    sector->lamps[1].z = sector_world(sz) + 7.3f;
    sector->lamps[1].height = 7.0f;
}

static void rebuild_world_geometry(void)
{
    int x, z;
    surface_count = 0;

    for (z = -WORLD_STREAM_RADIUS; z <= WORLD_STREAM_RADIUS; ++z) {
        for (x = -WORLD_STREAM_RADIUS; x <= WORLD_STREAM_RADIUS; ++x) {
            const int index = (z + WORLD_STREAM_RADIUS) *
                              (WORLD_STREAM_RADIUS * 2 + 1) +
                              (x + WORLD_STREAM_RADIUS);
            build_sector_ground(sectors[index].sector_x, sectors[index].sector_z);
        }
    }

    sceKernelDcacheWritebackRange(surface_vertices,
                                  surface_count * sizeof(WorldSurfaceVertex));
    geometry_dirty = 1;
}

void world_init(void)
{
    memset(sectors, 0, sizeof(sectors));
    memset(surface_vertices, 0, sizeof(surface_vertices));
    surface_count = 0;
    initialized = 0;
    geometry_dirty = 1;
    world_update(0.0f, 0.0f);
}

int world_update(float player_x, float player_z)
{
    const int sx = (int)floorf(player_x / WORLD_SECTOR_SIZE + 0.5f);
    const int sz = (int)floorf(player_z / WORLD_SECTOR_SIZE + 0.5f);
    int x, z, index = 0;

    if (initialized && sx == center_sector_x && sz == center_sector_z)
        return 0;

    center_sector_x = sx;
    center_sector_z = sz;
    initialized = 1;

    /* Fixed-size 5x5 cache: nearby sectors load, old distant sectors are replaced. */
    for (z = -WORLD_STREAM_RADIUS; z <= WORLD_STREAM_RADIUS; ++z) {
        for (x = -WORLD_STREAM_RADIUS; x <= WORLD_STREAM_RADIUS; ++x) {
            build_sector(&sectors[index++], sx + x, sz + z);
        }
    }

    rebuild_world_geometry();
    return 1;
}

int world_take_geometry_dirty(void)
{
    const int was_dirty = geometry_dirty;
    geometry_dirty = 0;
    return was_dirty;
}

unsigned int world_building_count(void)
{
    return WORLD_MAX_BUILDINGS;
}

const WorldBuilding *world_building(unsigned int index)
{
    const unsigned int sector = index / WORLD_BUILDINGS_PER_SECTOR;
    const unsigned int local = index % WORLD_BUILDINGS_PER_SECTOR;
    if (index >= WORLD_MAX_BUILDINGS) return 0;
    return &sectors[sector].buildings[local];
}

unsigned int world_collision_count(void)
{
    return world_building_count();
}

const WorldBox *world_collision_box(unsigned int index)
{
    const WorldBuilding *building = world_building(index);
    return building != 0 ? &building->bounds : 0;
}

unsigned int world_lamp_count(void)
{
    return WORLD_MAX_LAMPS;
}

const WorldLamp *world_lamp(unsigned int index)
{
    const unsigned int sector = index / WORLD_LAMPS_PER_SECTOR;
    const unsigned int local = index % WORLD_LAMPS_PER_SECTOR;
    if (index >= WORLD_MAX_LAMPS) return 0;
    return &sectors[sector].lamps[local];
}

unsigned int world_surface_vertex_count(void)
{
    return surface_count;
}

const WorldSurfaceVertex *world_surface_vertices(void)
{
    return surface_vertices;
}
