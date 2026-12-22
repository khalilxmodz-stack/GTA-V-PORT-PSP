#ifndef GTA5PORT_RENDER_H
#define GTA5PORT_RENDER_H
#include "player.h"
int render_init(void);
struct GameState;
void render_frame(const Player *player, const GameCamera *camera,
                  const struct GameState *game, float fps);
void render_shutdown(void);
#endif
