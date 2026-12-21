//
// Created by divmone on 10/28/2026.
//

#pragma once

#include <RmlUi/Core.h>
#include <RmlUi/Core/RenderInterface.h>

#include <memory>

class VulkanContext;

class UIRenderInterface : public Rml::RenderInterface {
public:
    UIRenderInterface(VulkanContext& renderer, float projectionHeight);
    UIRenderInterface(const UIRenderInterface&) = delete;
    UIRenderInterface& operator=(const UIRenderInterface&) = delete;
    ~UIRenderInterface() override;

    void SetProjectionHeight(float height) { projectionHeight_ = height; }

    Rml::CompiledGeometryHandle CompileGeometry(
        Rml::Span<const Rml::Vertex> vertices,
        Rml::Span<const int> indices) override;
    void RenderGeometry(Rml::CompiledGeometryHandle geometry,
                        Rml::Vector2f translation,
                        Rml::TextureHandle texture) override;
    void ReleaseGeometry(Rml::CompiledGeometryHandle geometry) override;
    Rml::TextureHandle LoadTexture(Rml::Vector2i& texture_dimensions,
                                   const Rml::String& source) override;
    Rml::TextureHandle GenerateTexture(
        Rml::Span<const unsigned char> source,
        Rml::Vector2i source_dimensions) override;
    void ReleaseTexture(Rml::TextureHandle texture) override;
    void EnableScissorRegion(bool enable) override;
    void SetScissorRegion(Rml::Rectanglei region) override;
private:
    VulkanContext& renderer_;
    struct Resources;
    std::unique_ptr<Resources> resources_;
    float projectionHeight_;
    Rml::Rectanglei clip_{};
    bool scissorEnabled_ = false;
};