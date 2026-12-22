#ifndef GTA5PORT_GAME_H
#define GTA5PORT_GAME_H

#include "player.h"

#define GAME_NPC_COUNT 3

typedef struct {
    float x, z, yaw;
    float speed;
    float yaw_rate;
    float lateral_speed;
    float steering;
    int occupied;
} GameVehicle;

typedef struct {
    float x, z, yaw;
    float health;
    float death_time;
    int alive;
} GameNpc;

typedef struct GameState {
    GameVehicle vehicle;
    GameNpc npcs[GAME_NPC_COUNT];
    float fire_cooldown;
    float muzzle_flash_time;
    float step_timer;
    int aiming;
    int kills;
    unsigned int previous_buttons;
} GameState;

void gameplay_init(GameState *game);
void gameplay_update(GameState *game, Player *player, GameCamera *camera,
                     const SceCtrlData *pad, float dt);

#endif
