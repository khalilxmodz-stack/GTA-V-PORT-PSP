#ifndef GTA5PORT_GAME_H
#define GTA5PORT_GAME_H

#include "player.h"

#define GAME_RAMP_COUNT 3
#define GAME_BARRIER_COUNT 3
#define GAME_WHEEL_COUNT 4

typedef struct {
    float x, z, yaw;
    float length, width, height;
} GameRamp;

typedef struct {
    float x, z, yaw;
    float half_width, half_length, height;
} GameBarrier;

typedef struct {
    float spin;
    float steer;
    float suspension;
    float suspension_velocity;
    float contact_height;
    int touching;
} GameWheel;

typedef struct {
    float x, y, z;
    float yaw, pitch, roll;
    float speed;
    float yaw_rate;
    float lateral_speed;
    float steering;
    float vertical_speed;
    float pitch_velocity;
    float roll_velocity;
    float suspension_compression;
    float camera_shake;
    float camera_time;
    GameWheel wheels[GAME_WHEEL_COUNT];
    int grounded;
    int occupied;
} GameVehicle;

typedef struct GameState {
    GameVehicle vehicle;
    GameRamp ramps[GAME_RAMP_COUNT];
    GameBarrier barriers[GAME_BARRIER_COUNT];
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
    float bullet_tracer_time;
    float tracer_start_x, tracer_start_y, tracer_start_z;
    float tracer_end_x, tracer_end_y, tracer_end_z;
    float impact_time;
    float impact_x, impact_y, impact_z;
    unsigned int shot_count;
} GameState;

void gameplay_init(GameState *game);
void gameplay_update(GameState *game, Player *player, GameCamera *camera,
                     const SceCtrlData *pad, float dt);
/* Entry point for enemy projectile/melee damage when attackers are added. */
void gameplay_player_hit(GameState *game, Player *player,
                         float direction_x, float direction_z,
                         float damage, float impulse);

#endif
