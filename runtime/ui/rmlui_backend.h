/* SDL_Render implementation of RmlUi's rendering boundary.
 *
 * This is intentionally ignorant of settings, bindings, and document structure.
 * LF2 keeps its SDL renderer implementation behind this narrow boundary.
 */
#ifndef LF2_RMLUI_BACKEND_H
#define LF2_RMLUI_BACKEND_H

#include <RmlUi/Core/RenderInterface.h>
#include <SDL3/SDL.h>

#include <memory>

#include "sprite_preview.h"

class RmlUiRenderBackend : public Rml::RenderInterface {
public:
    explicit RmlUiRenderBackend(SDL_Renderer *renderer);
    void BeginFrame();
    void EndFrame();
    /* Output pixels per dp. Icons are rasterised for it, so a change drops the loaded textures. */
    void SetPixelsPerDp(float pixels);
    lf2::ui::SpritePreview &sprite_preview() { return preview; }
    int SharedDeviceTexturesLoaded() const { return shared_device_textures_loaded; }

    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                Rml::Span<const int> indices) override;
    void ReleaseGeometry(Rml::CompiledGeometryHandle handle) override;
    void RenderGeometry(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation,
                        Rml::TextureHandle texture) override;
    Rml::TextureHandle LoadTexture(Rml::Vector2i &, const Rml::String &) override;
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> source,
                                       Rml::Vector2i dimensions) override;
    void ReleaseTexture(Rml::TextureHandle handle) override;
    void EnableScissorRegion(bool enable) override;
    void SetScissorRegion(Rml::Rectanglei region) override;

private:
    struct Geometry {
        std::unique_ptr<SDL_Vertex[]> vertices;
        int vertex_count = 0;
        std::unique_ptr<int[]> indices;
        int index_count = 0;
    };

    Rml::TextureHandle Upload(SDL_Surface *surface, SDL_ScaleMode sampling, Rml::Vector2i &dimensions);

    SDL_Renderer *renderer;
    float pixels_per_dp = 1.0f;
    lf2::ui::SpritePreview preview;
    SDL_BlendMode blend;
    SDL_Rect scissor{};
    bool scissor_enabled = false;
    int shared_device_textures_loaded = 0;
};

#endif
