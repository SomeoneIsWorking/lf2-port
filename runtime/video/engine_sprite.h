/* One sprite quad as quad.vert and quad.frag take it: its vertices and the sampling-chain uniform.
 * The frame (engine.c) and the menu's sprite preview (engine_preview.c) draw through these, so the
 * preview cannot drift from the game. The chain's own rules are spritefilter.h. */
#ifndef LF2_ENGINE_SPRITE_H
#define LF2_ENGINE_SPRITE_H

#include "engine.h"
#include "spritefilter.h"

typedef struct {
    float x, y, depth, u, v, r, g, b, a;
} QuadVertex;

/* The fragment uniform quad.frag declares: f_data, f_rect, f_pass[SPRITE_PASS_MAX],
 * f_outline, f_cut -- four floats each, and the pass array is the chain's own cap. */
enum { QUAD_UNIFORM_PASS0 = 8, QUAD_UNIFORM_FLOATS = QUAD_UNIFORM_PASS0 + 4 * SPRITE_PASS_MAX + 8 };

/* The AUTO factor of one quad: its magnification, which is the view's world scale measured where
 * it applies. Zero spans (a degenerate quad) fall back to 1 inside the helper. */
float engine_sprite_auto_factor(const EngineQuad *quad);

/* Grow the quad and its uv by the outline's width; nothing moves without an outline. */
void engine_sprite_grow(const SpriteChain *chain, float auto_factor, EngineQuad *quad);

/* Fill the QUAD_UNIFORM_FLOATS a filtered sprite carries. */
void engine_sprite_uniform(const SpriteChain *chain, float auto_factor, const EngineQuad *quad, float *flags);

/* Write the quad's six vertices. */
void engine_sprite_vertices(QuadVertex *vertices, const EngineQuad *quad, float depth);

#endif
