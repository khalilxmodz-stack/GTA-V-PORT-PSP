#ifndef GTA5PORT_WORLD_H
#define GTA5PORT_WORLD_H
typedef struct {
    float min_x, min_y, min_z;
    float max_x, max_y, max_z;
} WorldBox;
static const WorldBox world_collision_boxes[] = {
    { 2.6f, 0.0f,  1.5f,  3.8f, 1.35f,  2.7f},
    {-4.4f, 0.0f,  3.0f, -3.2f, 2.40f,  4.2f},
    { 2.2f, 0.0f, -6.5f,  5.2f, 1.00f, -5.5f}
};
#define WORLD_COLLISION_BOX_COUNT \
    (sizeof(world_collision_boxes) / sizeof(world_collision_boxes[0]))
#endif
