#ifndef GTA5PORT_WORLD_H
#define GTA5PORT_WORLD_H

typedef struct {
    float min_x, min_y, min_z;
    float max_x, max_y, max_z;
} WorldBox;

typedef struct {
    WorldBox bounds;
    float center_x, center_z;
    float width, depth, height;
    unsigned int wall_color;
    unsigned int side_color;
    unsigned int roof_color;
    unsigned int window_color;
} WorldBuilding;

typedef struct {
    float x, z, height;
} WorldLamp;

typedef struct {
    unsigned int color;
    float x, y, z;
} WorldSurfaceVertex;

#define WORLD_SECTOR_SIZE 64.0f
#define WORLD_STREAM_RADIUS 2
#define WORLD_SECTOR_COUNT 25
#define WORLD_BUILDINGS_PER_SECTOR 4
#define WORLD_MAX_BUILDINGS (WORLD_SECTOR_COUNT * WORLD_BUILDINGS_PER_SECTOR)
#define WORLD_LAMPS_PER_SECTOR 2
#define WORLD_MAX_LAMPS (WORLD_SECTOR_COUNT * WORLD_LAMPS_PER_SECTOR)
#define WORLD_MAX_SURFACE_VERTICES 4000

void world_init(void);
int world_update(float player_x, float player_z);
int world_take_geometry_dirty(void);

unsigned int world_building_count(void);
const WorldBuilding *world_building(unsigned int index);
unsigned int world_collision_count(void);
const WorldBox *world_collision_box(unsigned int index);

unsigned int world_lamp_count(void);
const WorldLamp *world_lamp(unsigned int index);

unsigned int world_surface_vertex_count(void);
const WorldSurfaceVertex *world_surface_vertices(void);

#endif
