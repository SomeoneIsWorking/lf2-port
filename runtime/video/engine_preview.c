#include "engine_preview.h"

#include "engine_sprite.h"
#include "engine_textures.h"
#include "lf2_log.h"

/* Room around the frame, in its own texels, so an outline at the feet is inside the square. */
enum { MARGIN_TEXELS = 3, QUAD_VERTICES = 6 };

static SDL_Renderer *renderer;
static SDL_GPUDevice *device;
static SDL_GPUGraphicsPipeline *pipeline;
static SDL_GPUSampler *sampler;
static SDL_GPUTextureFormat depth_format;

static SDL_GPUTexture *color, *depth;
static SDL_Texture *wrapped;
static SDL_GPUBuffer *vertices;
static SDL_GPUTransferBuffer *transfer;
static int target_size;
static int failed;

void engine_preview_init(SDL_Renderer *r, SDL_GPUDevice *d, SDL_GPUGraphicsPipeline *p, SDL_GPUSampler *s,
                         SDL_GPUTextureFormat format)
{
    renderer = r;
    device = d;
    pipeline = p;
    sampler = s;
    depth_format = format;
}

static void target_release(void)
{
    if (wrapped) SDL_DestroyTexture(wrapped);
    if (color) SDL_ReleaseGPUTexture(device, color);
    if (depth) SDL_ReleaseGPUTexture(device, depth);
    wrapped = NULL;
    color = depth = NULL;
    target_size = 0;
}

void engine_preview_shutdown(void)
{
    if (!device) return;
    target_release();
    if (vertices) SDL_ReleaseGPUBuffer(device, vertices);
    if (transfer) SDL_ReleaseGPUTransferBuffer(device, transfer);
    vertices = NULL;
    transfer = NULL;
    device = NULL;
}

static SDL_Texture *fail(const char *what)
{
    if (!failed) lf2_log_writef(LF2_LOG_INFO, "engine", "sprite preview: %s failed: %s\n", what, SDL_GetError());
    failed = 1;
    return NULL;
}

static int target_make(int size)
{
    if (wrapped && target_size == size) return 1;
    target_release();
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.width = info.height = (Uint32)size;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    color = SDL_CreateGPUTexture(device, &info);
    info.format = depth_format;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    depth = SDL_CreateGPUTexture(device, &info);
    if (!color || !depth) return 0;

    const SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, color);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, size);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, size);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_RGBA32);
    wrapped = SDL_CreateTextureWithProperties(renderer, p);
    SDL_DestroyProperties(p);
    if (!wrapped) return 0;
    SDL_SetTextureScaleMode(wrapped, SDL_SCALEMODE_NEAREST);
    target_size = size;
    return 1;
}

static int buffers_make(void)
{
    if (vertices && transfer) return 1;
    SDL_GPUBufferCreateInfo buffer;
    SDL_zero(buffer);
    buffer.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    buffer.size = QUAD_VERTICES * sizeof(QuadVertex);
    if (!vertices) vertices = SDL_CreateGPUBuffer(device, &buffer);
    SDL_GPUTransferBufferCreateInfo upload;
    SDL_zero(upload);
    upload.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    upload.size = buffer.size;
    if (!transfer) transfer = SDL_CreateGPUTransferBuffer(device, &upload);
    return vertices && transfer;
}

/* The frame centred in the square, as large as its margin allows. */
static EngineQuad quad_for(const EnginePreviewSprite *sprite, int size)
{
    const SDL_Rect f = sprite->frame;
    const SDL_Surface *sheet = sprite->sheet;
    const int longest = f.w > f.h ? f.w : f.h;
    const float scale = (float)size / (float)(longest + 2 * MARGIN_TEXELS);
    EngineQuad q = {0};
    q.w = (float)f.w * scale;
    q.h = (float)f.h * scale;
    q.x = ((float)size - q.w) * 0.5f;
    q.y = ((float)size - q.h) * 0.5f;
    q.u0 = (float)f.x / (float)sheet->w;
    q.v0 = (float)f.y / (float)sheet->h;
    q.u1 = (float)(f.x + f.w) / (float)sheet->w;
    q.v1 = (float)(f.y + f.h) / (float)sheet->h;
    q.source_x = (float)f.x;
    q.source_y = (float)f.y;
    q.source_w = (float)f.w;
    q.source_h = (float)f.h;
    q.r = q.g = q.b = q.a = 1.0f;
    q.sw = q.host_w = sheet->w;
    q.sh = q.host_h = sheet->h;
    q.host_argb = sheet->pixels;
    q.host_pitch = sheet->pitch;
    return q;
}

SDL_Texture *engine_preview_draw(const EnginePreviewSprite *sprite, const SpriteChain *chain, int size)
{
    if (!device || size <= 0 || !sprite->sheet) return NULL;
    if (!target_make(size)) {
        target_release();
        return fail("the target");
    }
    if (!buffers_make()) return fail("the vertex buffer");

    EngineQuad quad = quad_for(sprite, size);
    SDL_GPUTexture *sheet = engine_texture_for(&quad);
    if (!sheet) return fail("the sheet upload");

    float flags[QUAD_UNIFORM_FLOATS] = {1.0f};
    if (spritechain_active(chain)) {
        const float auto_factor = spritechain_auto_factor(1.0f, 1.0f, sprite->magnification, sprite->magnification);
        engine_sprite_uniform(chain, auto_factor, &quad, flags);
        engine_sprite_grow(chain, auto_factor, &quad);
    }
    QuadVertex *mapped = SDL_MapGPUTransferBuffer(device, transfer, true);
    if (!mapped) return fail("the vertex upload");
    engine_sprite_vertices(mapped, &quad, 0.5f);
    SDL_UnmapGPUTransferBuffer(device, transfer);

    SDL_GPUCommandBuffer *commands = SDL_AcquireGPUCommandBuffer(device);
    if (!commands) return fail("the command buffer");
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(commands);
    const SDL_GPUTransferBufferLocation from = {transfer, 0};
    const SDL_GPUBufferRegion into = {vertices, 0, QUAD_VERTICES * sizeof(QuadVertex)};
    SDL_UploadToGPUBuffer(copy, &from, &into, true);
    SDL_EndGPUCopyPass(copy);

    SDL_GPUColorTargetInfo color_target;
    SDL_zero(color_target);
    color_target.texture = color;
    color_target.clear_color = sprite->background;
    color_target.load_op = SDL_GPU_LOADOP_CLEAR;
    color_target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo depth_target;
    SDL_zero(depth_target);
    depth_target.texture = depth;
    depth_target.clear_depth = 1.0f;
    depth_target.load_op = SDL_GPU_LOADOP_CLEAR;
    depth_target.store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth_target.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth_target.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(commands, &color_target, 1, &depth_target);
    if (!pass) {
        SDL_SubmitGPUCommandBuffer(commands);
        return fail("the render pass");
    }
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    const SDL_GPUBufferBinding vertex_binding = {vertices, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &vertex_binding, 1);
    const SDL_GPUTextureSamplerBinding texture_binding = {sheet, sampler};
    SDL_BindGPUFragmentSamplers(pass, 0, &texture_binding, 1);
    const float view[4] = {(float)size, (float)size, 0.0f, 0.0f};
    SDL_PushGPUVertexUniformData(commands, 0, view, sizeof view);
    SDL_PushGPUFragmentUniformData(commands, 0, flags, sizeof flags);
    SDL_DrawGPUPrimitives(pass, QUAD_VERTICES, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    if (!SDL_SubmitGPUCommandBuffer(commands)) return fail("the submit");
    failed = 0;
    return wrapped;
}
