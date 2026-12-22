#ifndef GTA5PORT_GAME_H
#define GTA5PORT_GAME_H

#include "player.h"

#define GAME_RAMP_COUNT 3

typedef struct {
    float x, z, yaw;
    float length, width, height;
} GameRamp;

typedef struct {
    float x, y, z;
    float yaw, pitch, roll;
    float speed;
    float yaw_rate;
    float lateral_speed;
    float steering;
    float vertical_speed;
    float suspension_compression;
    int grounded;
    int occupied;
} GameVehicle;

typedef struct GameState {
    GameVehicle vehicle;
    GameRamp ramps[GAME_RAMP_COUNT];
    float fire_cooldown;
    float muzzle_flash_time;
    float step_timer;
    float transition_timer;
    float transition_from_x;
    float transition_from_z;
    float transition_target_x;
    float transition_target_z;
    float transition_from_yaw;
    int transition_state;
    int aiming;
    unsigned int previous_buttons;
} GameState;

void gameplay_init(GameState *game);
void gameplay_update(GameState *game, Player *player, GameCamera *camera,
                     const SceCtrlData *pad, float dt);

#endif
