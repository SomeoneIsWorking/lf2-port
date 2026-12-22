#include "engine_sprite.h"

float engine_sprite_auto_factor(const EngineQuad *quad)
{
    return spritechain_auto_factor(quad->source_w, quad->source_h, quad->w, quad->h);
}

/* An outline lives OUTSIDE the art, so the quad that carries one has to be bigger than the
 * frame: the geometry and its uv both grow by the outline's width, converted from chain pixels
 * to source texels and then to destination pixels. The uv rect the shader clamps against stays
 * the ORIGINAL frame, which is what makes the new margin read as empty rather than as a smear
 * of the border texel. */
void engine_sprite_grow(const SpriteChain *chain, float auto_factor, EngineQuad *e)
{
    const float m = spritechain_margin_texels(chain, auto_factor);
    if (m <= 0.0f || e->sw <= 0 || e->sh <= 0) return;
    const float span_w = e->source_w;
    const float span_h = e->source_h;
    if (span_w <= 0.0f || span_h <= 0.0f) return;
    const float ex = m * e->w / span_w, ey = m * e->h / span_h;
    const float du = m / (float)e->sw, dv = m / (float)e->sh;
    e->x -= ex;
    e->y -= ey;
    e->w += 2.0f * ex;
    e->h += 2.0f * ey;
    const float su = e->u0 <= e->u1 ? 1.0f : -1.0f, sv = e->v0 <= e->v1 ? 1.0f : -1.0f;
    e->u0 -= su * du;
    e->u1 += su * du;
    e->v0 -= sv * dv;
    e->v1 += sv * dv;
}

/* The chain, the quad's authoritative source rectangle in sheet texels, and the outline. Integer
 * source bounds are passed directly: texel-centre UV endpoints span extent-1 and cannot be
 * inverted back into a rectangle. */
void engine_sprite_uniform(const SpriteChain *chain, float auto_factor, const EngineQuad *q, float *flags)
{
    flags[0] = 1.0f;
    flags[1] = (float)chain->count;
    flags[2] = (float)chain->smooth;
    flags[3] = (float)chain->outline;
    flags[4] = q->source_x;
    flags[5] = q->source_y;
    flags[6] = q->source_w;
    flags[7] = q->source_h;
    for (int p = 0; p < chain->count; p++) {
        flags[QUAD_UNIFORM_PASS0 + p * 4] = spritechain_pass_factor(&chain->pass[p], auto_factor);
        flags[QUAD_UNIFORM_PASS0 + p * 4 + 1] = (float)chain->pass[p].kind;
    }
    const int outline_at = QUAD_UNIFORM_PASS0 + 4 * SPRITE_PASS_MAX;
    flags[outline_at + 0] = chain->outline_rgb[0];
    flags[outline_at + 1] = chain->outline_rgb[1];
    flags[outline_at + 2] = chain->outline_rgb[2];
    flags[outline_at + 3] = 1.0f;
    flags[outline_at + 4] = (float)spritechain_linear_cut(chain);
    flags[outline_at + 5] = (float)chain->inner;
}

void engine_sprite_vertices(QuadVertex *v, const EngineQuad *q, float depth)
{
    const float x0 = q->x, y0 = q->y, x1 = q->x + q->w, y1 = q->y + q->h;
    const QuadVertex a = {x0, y0, depth, q->u0, q->v0, q->r, q->g, q->b, q->a};
    const QuadVertex b = {x1, y0, depth, q->u1, q->v0, q->r, q->g, q->b, q->a};
    const QuadVertex c = {x1, y1, depth, q->u1, q->v1, q->r, q->g, q->b, q->a};
    const QuadVertex d = {x0, y1, depth, q->u0, q->v1, q->r, q->g, q->b, q->a};
    v[0] = a;
    v[1] = b;
    v[2] = c;
    v[3] = a;
    v[4] = c;
    v[5] = d;
}
