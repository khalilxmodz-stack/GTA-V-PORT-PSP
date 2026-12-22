#ifndef GTA5PORT_PLAYER_H
#define GTA5PORT_PLAYER_H
#include <pspctrl.h>
typedef struct {
    float x, y, z;
    float vx, vy, vz;
    float yaw;
    float animation_time;
    unsigned int previous_buttons;
    int grounded;
    int movement_state;
} Player;
typedef struct {
    float yaw;
    float distance;
    float height;
} GameCamera;
void player_init(Player *player);
void camera_init(GameCamera *camera);
void player_update(Player *player, GameCamera *camera, const SceCtrlData *pad, float dt);
#endif
