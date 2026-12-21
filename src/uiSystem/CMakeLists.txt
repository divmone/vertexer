find_package(RmlUi REQUIRED)
find_package(SDL3 REQUIRED)

add_engine_module(uiSystem
    include/uiSystem/UISystem.hpp
    src/UISystem.cpp
    src/UIRenderInterface.hpp src/UIRenderInterface.cpp
    src/sdl/RmlUi_Platform_SDL.h src/sdl/RmlUi_Platform_SDL.cpp
)

target_compile_definitions(uiSystem PRIVATE RMLUI_SDL_VERSION_MAJOR=3)
target_link_libraries(uiSystem PRIVATE RmlUi::RmlUi renderSystem SDL3::SDL3)
