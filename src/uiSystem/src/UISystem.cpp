#include <renderSystem/VulkanContext.hpp>
#include <stdexcept>
#include <filesystem>
#include <uiSystem/UISystem.hpp>
#include <unordered_map>

#include "UIRenderInterface.hpp"
#include "sdl/RmlUi_Platform_SDL.h"

struct UISystem::Impl final : Rml::EventListener {
    VulkanContext& renderer;
    SDL_Window* window;
    SystemInterface_SDL system;
    UIRenderInterface graphics;
    Rml::Context* context = nullptr;
    Rml::ElementDocument* document = nullptr;
    std::unordered_map<std::string, std::function<void()>> clicks;

    Impl(VulkanContext& vk, SDL_Window* target)
        : renderer(vk), window(target), graphics(vk, 1.f) {
        system.SetWindow(window);
        Rml::SetSystemInterface(&system);
        Rml::SetRenderInterface(&graphics);
        if (!Rml::Initialise()) {
            Rml::SetRenderInterface(nullptr);
            Rml::SetSystemInterface(nullptr);
            throw std::runtime_error("UI initialization failed");
        }
        try {
            int w, h;
            if (!SDL_GetWindowSizeInPixels(window, &w, &h)) {
                throw std::runtime_error(SDL_GetError());
            }
            graphics.SetProjectionHeight(float(h));
            context = Rml::CreateContext("main", {w, h});
            if (!context) {
                throw std::runtime_error("UI context creation failed");
            }
            context->SetDensityIndependentPixelRatio(
                SDL_GetWindowDisplayScale(window));
        } catch (...) {
            Rml::Shutdown();
            throw;
        }
    }

    ~Impl() override { Rml::Shutdown(); }

    Rml::Element* Element(const std::string& id) const {
        auto* element = document ? document->GetElementById(id) : nullptr;
        if (!element) {
            throw std::runtime_error("Unknown UI element: " + id);
        }
        return element;
    }

    void ProcessEvent(Rml::Event& event) override {
        for (auto* e = event.GetTargetElement(); e; e = e->GetParentNode()) {
            auto it = clicks.find(e->GetId());
            if (it != clicks.end()) {
                // A callback may replace the document or its own registration.
                auto callback = it->second;
                callback();
                return;
            }
        }
    }
};

UISystem::UISystem(VulkanContext& renderer, SDL_Window* window)
    : impl_(std::make_unique<Impl>(renderer, window)) {}

UISystem::~UISystem() = default;

void UISystem::LoadFont(const std::string& path) {
    if (!Rml::LoadFontFace(path)) {
        throw std::runtime_error("Cannot load font: " + path);
    }
}

void UISystem::LoadDocument(const std::string& path) {
    const auto source = std::filesystem::absolute(path).lexically_normal().generic_string();
    auto* doc = impl_->context->LoadDocument(source);
    if (!doc) {
        throw std::runtime_error("Cannot load UI document: " + path);
    }
    if (impl_->document) {
        impl_->document->RemoveEventListener("click", impl_.get());
        impl_->document->Close();
    }
    impl_->clicks.clear();
    impl_->document = doc;
    doc->AddEventListener("click", impl_.get());
    doc->Show();
}

void UISystem::OnClick(const std::string& id, std::function<void()> callback) {
    impl_->Element(id);
    if (callback) {
        impl_->clicks[id] = std::move(callback);
    } else {
        impl_->clicks.erase(id);
    }
}

void UISystem::SetText(const std::string& id, const std::string& text) {
    impl_->Element(id)->SetInnerRML(Rml::StringUtilities::EncodeRml(text));
}

void UISystem::SetVisible(const std::string& id, bool visible) {
    auto* element = impl_->Element(id);
    if (visible) {
        element->RemoveProperty("display");
    } else {
        element->SetProperty("display", "none");
    }
}

void UISystem::ProcessEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
        Resize(event.window.data1, event.window.data2);
        return;
    }
    auto copy = event;
    RmlSDL::InputEventHandler(impl_->context, impl_->window, copy);
}

void UISystem::Resize(int width, int height) {
    if (width <= 0 || height <= 0) {
        return;
    }
    impl_->graphics.SetProjectionHeight(float(height));
    impl_->context->SetDimensions({width, height});
    impl_->renderer.SetProj2dMatrix(
        glm::orthoZO(0.f, float(width), float(height), 0.f, 0.f, 10.f));
}

void UISystem::Update() {
    impl_->context->Update();
}

void UISystem::Render() {
    impl_->context->Render();
}
