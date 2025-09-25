#pragma once
#include <SDL2/SDL_events.h>
#include <array>
#include <unordered_map>

namespace chip8 {
    inline namespace input {

        static inline std::unordered_map<SDL_Scancode, int> KEY_MAP = {
            {SDL_SCANCODE_1, 1},
            {SDL_SCANCODE_2, 2},
            {SDL_SCANCODE_3, 3},
            {SDL_SCANCODE_4, 0xC},
            {SDL_SCANCODE_Q, 4},
            {SDL_SCANCODE_W, 5},
            {SDL_SCANCODE_E, 6},
            {SDL_SCANCODE_R, 0xD},
            {SDL_SCANCODE_A, 7},
            {SDL_SCANCODE_S, 8},
            {SDL_SCANCODE_D, 9},
            {SDL_SCANCODE_F, 0xE},
            {SDL_SCANCODE_Z, 0xA},
            {SDL_SCANCODE_X, 0x0},
            {SDL_SCANCODE_C, 0xB},
            {SDL_SCANCODE_V, 0xF},
        };

        template<size_t N>
        class KeyStateManager {
            std::array<bool, N> KeyState = {};

            KeyStateManager() = default;

            public:
                static KeyStateManager& instance() {
                    static KeyStateManager<N> inst{};
                    return inst;
                }

                bool get(int key_index) const {
                    return KeyState[key_index & (N - 1)];
                }

                bool handle_sdl_event(SDL_Event& event) {
                    if (event.type != SDL_KEYDOWN && event.type != SDL_KEYUP)
                        return false;
                    SDL_Scancode key = event.key.keysym.scancode;

                    auto it = KEY_MAP.find(key);
                    if (it == KEY_MAP.end()) return false;

                    int chip8_key = it->second;
                    KeyState[chip8_key] = (event.type == SDL_KEYDOWN);

                    #ifdef DEBUG_MODE
                    std::clog << "Key state changed: " << chip8_key
                              << " to " << KeyState[chip8_key] << std::endl;
                    #endif

                    return true;
                }
        };

        using chip8KSM = KeyStateManager<16>;

    } // namespace input

} // namespace chip8
