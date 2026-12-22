#ifndef GTA5PORT_PLAYER_H
#define GTA5PORT_PLAYER_H

#include <pspctrl.h>

typedef struct {
    float x, y, z;
    float vx, vy, vz;
    float yaw;
    float animation_time;
    float gait_phase;
    float gait_blend;
    float sprint_blend;
    unsigned int previous_buttons;
    int grounded;
    int movement_state; /* 0 idle, 1 walk, 2 run, 3 airborne */
} Player;

typedef struct {
    float yaw;
    float target_yaw;
    float pitch;
    float target_pitch;
    float distance;
    float target_distance;
    float height;
    float shoulder_offset;
    float fov;
    float position_x;
    float position_y;
    float position_z;
    int initialized;
} GameCamera;

void player_init(Player *player);
void camera_init(GameCamera *camera);
void player_update(Player *player, GameCamera *camera,
                   const SceCtrlData *pad, float dt);

#endif
