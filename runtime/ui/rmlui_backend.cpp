#include "rmlui_backend.h"
#include "device_assets.h"

extern "C" {
#include "paths.h"
}

#include <RmlUi/Core/Core.h>

RmlUiRenderBackend::RmlUiRenderBackend(SDL_Renderer *renderer) : renderer(renderer)
{
    blend =
        SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
                                   SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
}

void RmlUiRenderBackend::BeginFrame()
{
    /* RmlUi's clip rectangles belong to one document render. The game renderer uses the same
     * SDL_Renderer before and after us, so inheriting the last element's clip on the next frame
     * clips the game itself to that element. Start and finish at the shared boundary's neutral
     * state, just as RmlUi's reference SDL backend resets its viewport before drawing. */
    SDL_SetRenderViewport(renderer, nullptr);
    SDL_SetRenderClipRect(renderer, nullptr);
    scissor_enabled = false;
    SDL_SetRenderDrawBlendMode(renderer, blend);
}

void RmlUiRenderBackend::EndFrame()
{
    SDL_SetRenderClipRect(renderer, nullptr);
    SDL_SetRenderViewport(renderer, nullptr);
    scissor_enabled = false;
}

Rml::CompiledGeometryHandle RmlUiRenderBackend::CompileGeometry(Rml::Span<const Rml::Vertex> source_vertices,
                                                                Rml::Span<const int> source_indices)
{
    auto geometry = std::make_unique<Geometry>();
    geometry->vertex_count = (int)source_vertices.size();
    geometry->vertices.reset(new SDL_Vertex[geometry->vertex_count]);
    for (int i = 0; i < geometry->vertex_count; i++) {
        const Rml::Vertex &v = source_vertices[i];
        geometry->vertices[i].position = {v.position.x, v.position.y};
        geometry->vertices[i].tex_coord = {v.tex_coord.x, v.tex_coord.y};
        geometry->vertices[i].color = {
            static_cast<float>(v.colour.red) / 255.f, static_cast<float>(v.colour.green) / 255.f,
            static_cast<float>(v.colour.blue) / 255.f, static_cast<float>(v.colour.alpha) / 255.f};
    }
    geometry->index_count = (int)source_indices.size();
    geometry->indices.reset(new int[geometry->index_count]);
    std::memcpy(geometry->indices.get(), source_indices.data(), (size_t)geometry->index_count * sizeof(int));
    return reinterpret_cast<Rml::CompiledGeometryHandle>(geometry.release());
}

void RmlUiRenderBackend::ReleaseGeometry(Rml::CompiledGeometryHandle handle)
{
    delete reinterpret_cast<Geometry *>(handle);
}

void RmlUiRenderBackend::RenderGeometry(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation,
                                        Rml::TextureHandle texture)
{
    Geometry *geometry = reinterpret_cast<Geometry *>(handle);
    std::unique_ptr<SDL_Vertex[]> vertices(new SDL_Vertex[geometry->vertex_count]);
    for (int i = 0; i < geometry->vertex_count; i++) {
        vertices[i] = geometry->vertices[i];
        vertices[i].position.x += translation.x;
        vertices[i].position.y += translation.y;
    }
    SDL_RenderGeometry(renderer, reinterpret_cast<SDL_Texture *>(texture), vertices.get(), geometry->vertex_count,
                       geometry->indices.get(), geometry->index_count);
}

void RmlUiRenderBackend::SetPixelsPerDp(float pixels)
{
    if (pixels == pixels_per_dp) return;
    pixels_per_dp = pixels;
    Rml::ReleaseTextures(this);
}

Rml::TextureHandle RmlUiRenderBackend::Upload(SDL_Surface *surface, SDL_ScaleMode sampling, Rml::Vector2i &dimensions)
{
    if (surface && surface->format != SDL_PIXELFORMAT_RGBA32) {
        SDL_Surface *converted = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
        SDL_DestroySurface(surface);
        surface = converted;
    }
    if (!surface || !SDL_PremultiplySurfaceAlpha(surface, false)) {
        if (surface) SDL_DestroySurface(surface);
        return 0;
    }
    dimensions = {surface->w, surface->h};
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroySurface(surface);
    if (texture) {
        SDL_SetTextureBlendMode(texture, blend);
        SDL_SetTextureScaleMode(texture, sampling);
    }
    return reinterpret_cast<Rml::TextureHandle>(texture);
}

Rml::TextureHandle RmlUiRenderBackend::LoadTexture(Rml::Vector2i &dimensions, const Rml::String &source)
{
    /* Drawn afresh each frame into one engine-owned texture, so it is neither uploaded nor freed here. */
    if (source.find(lf2::ui::kSpritePreviewSource) != Rml::String::npos) {
        SDL_Texture *texture = preview.texture();
        if (!texture) return 0;
        dimensions = {texture->w, texture->h};
        return reinterpret_cast<Rml::TextureHandle>(texture);
    }

    /* A fighter's face from the player's own files, sampled as the game samples its pixel art. */
    static const Rml::String FIGHTER = "fighter/";
    if (const size_t at = source.find(FIGHTER); at != Rml::String::npos) {
        const Rml::String path = "sprite\\sys\\" + source.substr(at + FIGHTER.size());
        return Upload(SDL_LoadBMP(lf2_host_path(path.c_str())), SDL_SCALEMODE_NEAREST, dimensions);
    }

    const DeviceAsset asset = device_asset_from_source(source.c_str());
    if (asset == DEVICE_ASSET_INVALID) return 0;
    /* The menu shows these at 24 to 30dp. Twice that in output pixels keeps the SVG's own edges
     * through one linear reduction; a larger raster would skip texels and look rough. */
    const float height = 60.0f * pixels_per_dp;
    const Rml::TextureHandle texture = Upload(
        device_asset_rasterize(asset, static_cast<int>(height * device_asset_aspect(asset)), static_cast<int>(height)),
        SDL_SCALEMODE_LINEAR, dimensions);
    if (texture) shared_device_textures_loaded++;
    return texture;
}

Rml::TextureHandle RmlUiRenderBackend::GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i dimensions)
{
    SDL_Texture *texture =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, dimensions.x, dimensions.y);
    if (!texture) return 0;
    SDL_SetTextureBlendMode(texture, blend);
    /* SDL3 returns true on success. Treating it like SDL2's integer status destroyed every
     * successfully uploaded font atlas, leaving RmlUi to draw glyph quads as solid blocks. */
    if (!SDL_UpdateTexture(texture, nullptr, source.data(), dimensions.x * 4)) {
        SDL_DestroyTexture(texture);
        return 0;
    }
    /* FreeType rasterizes glyphs at the computed dp pixel size. Linear sampling preserves
     * that coverage for fractional placement without turning the atlas into a fixed-size UI
     * buffer; the geometry and atlas both remain in drawable pixels. */
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
    return reinterpret_cast<Rml::TextureHandle>(texture);
}

void RmlUiRenderBackend::ReleaseTexture(Rml::TextureHandle handle)
{
    SDL_Texture *texture = reinterpret_cast<SDL_Texture *>(handle);
    if (texture && texture != preview.texture()) SDL_DestroyTexture(texture);
}

void RmlUiRenderBackend::EnableScissorRegion(bool enable)
{
    SDL_SetRenderClipRect(renderer, enable ? &scissor : nullptr);
    scissor_enabled = enable;
}

void RmlUiRenderBackend::SetScissorRegion(Rml::Rectanglei region)
{
    scissor.x = region.Left();
    scissor.y = region.Top();
    scissor.w = region.Width();
    scissor.h = region.Height();
    if (scissor_enabled) SDL_SetRenderClipRect(renderer, &scissor);
}
