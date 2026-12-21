#include "UIRenderInterface.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <glm/gtc/color_space.hpp>
#include <map>
#include <renderSystem/VulkanContext.hpp>
#include <tuple>

namespace {
using Key = std::tuple<Rml::TextureHandle, float, float, float, float>;

struct Geometry {
    std::vector<Vertex2d> vertices;
    std::vector<uint32_t> indices;
    std::map<Key, SpriteHandle> sprites;
};

// Clip in local coordinates since DrawSprite has no scissor parameter.
void Clip(std::vector<Vertex2d>& polygon, int axis, float edge, bool lower) {
    if (polygon.empty()) {
        return;
    }
    std::vector<Vertex2d> result;
    auto a = polygon.back();
    auto inside = [&](const Vertex2d& v) {
        return lower ? v.pos[axis] >= edge : v.pos[axis] <= edge;
    };
    for (const auto& b : polygon) {
        if (inside(a) != inside(b)) {
            float t = (edge - a.pos[axis]) / (b.pos[axis] - a.pos[axis]);
            result.push_back({glm::mix(a.pos, b.pos, t),
                              glm::mix(a.color, b.color, t),
                              glm::mix(a.texCoord, b.texCoord, t)});
        }
        if (inside(b)) {
            result.push_back(b);
        }
        a = b;
    }
    polygon.swap(result);
}
}  // namespace

struct UIRenderInterface::Resources {
    uintptr_t next = 1;
    std::unordered_map<uintptr_t, Geometry> meshes;
    std::unordered_map<uintptr_t, ImageData> textures;
};

UIRenderInterface::UIRenderInterface(VulkanContext& renderer,
                                     float projectionHeight)
    : renderer_(renderer),
      resources_(std::make_unique<Resources>()),
      projectionHeight_(projectionHeight) {}

UIRenderInterface::~UIRenderInterface() = default;

Rml::CompiledGeometryHandle UIRenderInterface::CompileGeometry(
    Rml::Span<const Rml::Vertex> vertices, Rml::Span<const int> indices) {
    if (vertices.empty() || indices.empty() || indices.size() % 3) {
        return 0;
    }
    Geometry mesh;
    mesh.vertices.reserve(vertices.size());
    for (const auto& v : vertices) {
        const auto c = v.colour;
        glm::vec3 rgb(c.red, c.green, c.blue);
        rgb /= float(std::max(1, int(c.alpha)));
        mesh.vertices.push_back(
            {{v.position.x, v.position.y},
             {glm::convertSRGBToLinear(rgb), c.alpha / 255.f},
             {v.tex_coord.x, v.tex_coord.y}});
    }
    mesh.indices.assign(indices.begin(), indices.end());
    const auto handle = resources_->next++;
    resources_->meshes.emplace(handle, std::move(mesh));
    return handle;
}

void UIRenderInterface::RenderGeometry(Rml::CompiledGeometryHandle geometry,
                                       Rml::Vector2f translation,
                                       Rml::TextureHandle texture) {
    auto it = resources_->meshes.find(geometry);
    if (it == resources_->meshes.end()) {
        return;
    }
    auto& mesh = it->second;
    const auto image = resources_->textures.find(texture);
    if (texture && image == resources_->textures.end()) {
        return;
    }

    float l = 0, t = 0, r = 0, b = 0;
    if (scissorEnabled_) {
        l = float(clip_.Left()) - translation.x;
        t = float(clip_.Top()) - translation.y;
        r = float(clip_.Right()) - translation.x;
        b = float(clip_.Bottom()) - translation.y;
        if (l >= r || t >= b) {
            return;
        }
    }
    Key key{texture, l, t, r, b};
    auto cached = mesh.sprites.find(key);
    if (cached == mesh.sprites.end()) {
        SpriteData data;
        if (!scissorEnabled_) {
            data.vertices_ = mesh.vertices;
            data.indices_ = mesh.indices;
        } else {
            for (size_t i = 0; i < mesh.indices.size(); i += 3) {
                std::vector<Vertex2d> poly;
                for (size_t j = 0; j < 3; ++j) {
                    poly.push_back(mesh.vertices.at(mesh.indices[i + j]));
                }
                Clip(poly, 0, l, true);
                Clip(poly, 0, r, false);
                Clip(poly, 1, t, true);
                Clip(poly, 1, b, false);
                if (poly.size() < 3) {
                    continue;
                }
                auto base = uint32_t(data.vertices_.size());
                data.vertices_.insert(data.vertices_.end(), poly.begin(),
                                      poly.end());
                for (uint32_t j = 2; j < poly.size(); ++j) {
                    data.indices_.insert(data.indices_.end(),
                                         {base, base + j - 1, base + j});
                }
            }
            if (data.indices_.empty()) {
                return;
            }
        }

        // The 2D pipeline culls clockwise triangles in framebuffer space.
        for (size_t i = 0; i < data.indices_.size(); i += 3) {
            const auto& a = data.vertices_[data.indices_[i]].pos;
            const auto u = data.vertices_[data.indices_[i + 1]].pos - a;
            const auto v = data.vertices_[data.indices_[i + 2]].pos - a;
            if (u.x * v.y > u.y * v.x) {
                std::swap(data.indices_[i + 1], data.indices_[i + 2]);
            }
        }

        auto& dst = data.image_;
        dst.width = texture ? image->second.width : 1;
        dst.height = texture ? image->second.height : 1;
        dst.channels = 4;
        const size_t bytes = size_t(dst.width) * dst.height * 4;
        dst.data = static_cast<unsigned char*>(std::malloc(bytes));
        if (!dst.data) {
            return;
        }
        if (texture) {
            std::memcpy(dst.data, image->second.data, bytes);
        } else {
            // A white texel leaves the interpolated vertex color unchanged.
            std::memset(dst.data, 255, bytes);
        }
        cached = mesh.sprites.emplace(key, renderer_.AddSpriteData(data)).first;
    }
    Sprite sprite;
    sprite.handle_ = cached->second;
    sprite.transform_.pos_ = {translation.x, projectionHeight_ - translation.y};
    sprite.transform_.scale_ = {1.f, -1.f};
    renderer_.DrawSprite(sprite);
}

void UIRenderInterface::ReleaseGeometry(Rml::CompiledGeometryHandle geometry) {
    resources_->meshes.erase(geometry);
}

Rml::TextureHandle UIRenderInterface::LoadTexture(Rml::Vector2i& dimensions,
                                                  const Rml::String& source) {
    ImageData image;
    int w, h;
    image.data = stbi_load(source.c_str(), &w, &h, nullptr, STBI_rgb_alpha);
    if (!image.data) {
        return 0;
    }
    image.width = w;
    image.height = h;
    image.channels = 4;
    dimensions = {w, h};
    const auto handle = resources_->next++;
    resources_->textures.emplace(handle, std::move(image));
    return handle;
}

Rml::TextureHandle UIRenderInterface::GenerateTexture(
    Rml::Span<const unsigned char> source, Rml::Vector2i size) {
    if (size.x <= 0 || size.y <= 0 ||
        source.size() != size_t(size.x) * size.y * 4) {
        return 0;
    }
    ImageData image;
    image.width = size.x;
    image.height = size.y;
    image.channels = 4;
    image.data = static_cast<unsigned char*>(std::malloc(source.size()));
    if (!image.data) {
        return 0;
    }
    // RmlUi generates premultiplied RGBA, unlike images loaded by stb.
    for (size_t i = 0; i < source.size(); i += 4) {
        const auto alpha = source[i + 3];
        for (int j = 0; j < 3; ++j) {
            image.data[i + j] = static_cast<unsigned char>(
                alpha ? std::min(255, (source[i + j] * 255 + alpha / 2) / alpha)
                      : 0);
        }
        image.data[i + 3] = alpha;
    }
    const auto handle = resources_->next++;
    resources_->textures.emplace(handle, std::move(image));
    return handle;
}

void UIRenderInterface::ReleaseTexture(Rml::TextureHandle texture) {
    if (texture) {
        resources_->textures.erase(texture);
    }
}

void UIRenderInterface::EnableScissorRegion(bool enable) {
    scissorEnabled_ = enable;
}

void UIRenderInterface::SetScissorRegion(Rml::Rectanglei region) {
    clip_ = region;
}
