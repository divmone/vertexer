#pragma once

#include <functional>
#include <memory>
#include <string>

class VulkanContext;
struct SDL_Window;
union SDL_Event;

class UISystem {
public:
    UISystem(VulkanContext& renderer, SDL_Window* window);
    ~UISystem();

    void LoadFont(const std::string& path);
    void LoadDocument(const std::string& path);
    void OnClick(const std::string& id, std::function<void()> callback);
    void SetText(const std::string& id, const std::string& text);
    void SetVisible(const std::string& id, bool visible);

    void ProcessEvent(const SDL_Event& event);
    void Resize(int width, int height);
    void Update();
    void Render();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
