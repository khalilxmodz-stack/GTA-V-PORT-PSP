#ifndef GTA5PORT_ANIMATION_H
#define GTA5PORT_ANIMATION_H

#include "generated_trevor.h"
#include "player.h"

void animation_deform_vertices(const GtaVertex *source,
                               GtaVertex *destination,
                               unsigned int vertex_count,
                               const Player *player);

#endif
