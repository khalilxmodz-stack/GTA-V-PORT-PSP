#ifndef GTA5PORT_PLAYER_H
#define GTA5PORT_PLAYER_H

#include <pspctrl.h>

typedef enum {
    PLAYER_STATE_IDLE = 0,
    PLAYER_STATE_WALK,
    PLAYER_STATE_RUN,
    PLAYER_STATE_SPRINT,
    PLAYER_STATE_JUMP_RISE,
    PLAYER_STATE_JUMP_FALL,
    PLAYER_STATE_LAND
} PlayerMotionState;

typedef struct {
    float radius;
    float height;
} CapsuleCollider;

typedef struct {
    float x, y, z;       /* Position is the centre of the feet. */
    float vx, vy, vz;
    float yaw;
    float animation_time;
    float gait_phase;
    float gait_blend;
    float run_blend;
    float sprint_blend;
    float air_blend;
    float landing_blend;
    float vehicle_enter_blend;
    float weapon_recoil;
    float jump_buffer_time;
    float coyote_time;
    float landing_timer;
    float landing_impact;
    float air_time;
    unsigned int previous_buttons;
    int grounded;
    int aiming;
    PlayerMotionState movement_state;
    CapsuleCollider capsule;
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
