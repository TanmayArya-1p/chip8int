#pragma once
#include "config.hh"
#include "instruction.hh"
#include <SDL2/SDL.h>
#include <SDL2/SDL_surface.h>
#include <SDL2/SDL_video.h>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <sys/types.h>
#include <vector>


namespace chip8 {
    using Coordinate = uint8_t;

    constexpr Coordinate SCREEN_HEIGHT = 32;
    constexpr Coordinate SCREEN_WIDTH = 64;

    template<Coordinate Screen_Height = SCREEN_HEIGHT , Coordinate Screen_Width = SCREEN_WIDTH>
    class gen_Display {
        static_assert((Screen_Height&(Screen_Height - 1)) == 0, "height needs to be p2");
        static_assert((Screen_Width&(Screen_Width - 1)) == 0, "width needs to be p2");

        SDL_Window* window;
        SDL_Surface* winsurface;

        std::array<std::array<bool, Screen_Width>, Screen_Height> pixels = {};
        int scale;

        public:
            gen_Display(int scale) : scale(scale) {
               	if ( SDL_Init( SDL_INIT_EVERYTHING ) < 0 ) {
              		throw std::runtime_error("SDL initialization failed");
               	}
                this->window = SDL_CreateWindow(WINDOW_NAME, SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED , scale*SCREEN_WIDTH, scale*SCREEN_HEIGHT, SDL_WINDOW_SHOWN);
                if(!this->window) {
                    std::cerr << "Error creating window: " << SDL_GetError() << std::endl;
                    throw std::runtime_error("Error creating window");
                }
                this->winsurface = SDL_GetWindowSurface(this->window);
                if(!this->winsurface) {
                    std::cerr << "Error creating window: " << SDL_GetError() << std::endl;
                    throw std::runtime_error("Error creating window");
                }
                this->clear();
            }

            ~gen_Display() {
                SDL_DestroyWindow(this->window);
                SDL_Quit();
            }

            bool draw_sprite(Coordinate x, Coordinate y, std::vector<Nibble> sprite) {
                bool erased = false;
                for(auto i{0uz} ; i < sprite.size() ; i++) {
                    for(auto j{0uz} ; j<8 ; j++) {
                        if(sprite[i] & (0x80 >> j)) {

                            int XX = (x+j)&(SCREEN_WIDTH-1);
                            int YY = (y+i)&(SCREEN_HEIGHT-1);

                            this->pixels[YY][XX] ^= true;

                            SDL_Rect rect =
                            {
                                static_cast<int>((XX) * this->scale),
                                static_cast<int>((YY) * this->scale),
                                this->scale,
                                this->scale
                            };

                            uint8_t col = 255;
                            if(this->pixels[YY][XX]) {
                            } else {
                                erased = true;
                                col = 0;
                            }
                            SDL_FillRect(this->winsurface, &rect, SDL_MapRGB( this->winsurface->format, col, col, col ));
                        }
                    }
                }
                SDL_UpdateWindowSurface(this->window);
                return erased;
            }

            void clear() {
                SDL_FillRect(this->winsurface, NULL, SDL_MapRGB( this->winsurface->format, 0, 0, 0 ));
                for(auto& row : this->pixels) row.fill(false);
                SDL_UpdateWindowSurface(this->window);
            }

            std::array<std::array<bool, Screen_Width>, Screen_Height> capture_pixels() const {
                return pixels;
            }

            // for snapshot restore
            void restore_pixels(const std::array<std::array<bool, Screen_Width>, Screen_Height>& px) {
                pixels = px;
                SDL_FillRect(this->winsurface, NULL, SDL_MapRGB(this->winsurface->format, 0, 0, 0));
                for (int y = 0; y < Screen_Height; ++y) {
                    for (int x = 0; x < Screen_Width; ++x) {
                        if (pixels[y][x]) {
                            SDL_Rect rect = {
                                x * this->scale,
                                y * this->scale,
                                this->scale,
                                this->scale
                            };
                            SDL_FillRect(this->winsurface, &rect,
                                SDL_MapRGB(this->winsurface->format, 255, 255, 255));
                        }
                    }
                }
                SDL_UpdateWindowSurface(this->window);
            }
    };

    using Display = gen_Display<SCREEN_HEIGHT, SCREEN_WIDTH>;
} // namespace chip8
