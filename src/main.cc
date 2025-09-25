#include <SDL2/SDL_events.h>

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>

#include "../include/config.hh"
#include "../include/display.hh"
#include "../include/input.hh"
#include "../include/interpreter.hh"
#include "../include/memory.hh"

constexpr double TIMER_REDUCTION_PERIOD = 1000.0 / 60.0;

int main(int argc, char *argv[]) {
  // chip8 rom_file display_scale cycle_delay
  if (argc < 2) {
    std::cerr << "Usage: " << argv[0]
              << " <rom_file> [scale] [cycle_delay_ms]\n";
    return 1;
  }

  int scale = (argc > 2) ? std::atoi(argv[2]) : 10;
  int cycle_delay = (argc > 3) ? std::atoi(argv[3]) : 2;

  auto display = std::make_shared<chip8::Display>(scale);
  auto memory = std::make_shared<chip8::Memory>();

  memory->load_rom(argv[1]);
  chip8::CPU<> cpu(memory, display);

  cpu.set_pc(0x200);

  SDL_Event event;
  bool quit = false;

  int ctr = 0;
  auto start_time = std::chrono::high_resolution_clock::now();
  auto last_timer = start_time;

  while (!quit) {
    auto now = std::chrono::high_resolution_clock::now();
    auto elapsed =
        std::chrono::duration<double, std::milli>(now - last_timer).count();

    if (elapsed >= TIMER_REDUCTION_PERIOD) {
      int ticks = static_cast<int>(elapsed / TIMER_REDUCTION_PERIOD);
      cpu.registers.delay_timer = (cpu.registers.delay_timer > ticks)
                                      ? cpu.registers.delay_timer - ticks
                                      : 0;
      cpu.registers.sound_timer = (cpu.registers.sound_timer > ticks)
                                      ? cpu.registers.sound_timer - ticks
                                      : 0;
      last_timer = now;
    }

    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_QUIT) {
        quit = true;
      } else {
        bool was_key = chip8::chip8KSM::instance().handle_sdl_event(event);
        if (was_key && cpu.waiting_keypress) {
          cpu.waiting_keypress = false;
          cpu.registers.pc += 2;
        }
      }
    }

    SDL_Delay(cycle_delay);
    cpu.next_instruction();
    ctr++;
  }

#ifdef DEBUG_MODE
  std::cout << "Instructions executed: " << ctr << "\n";
#endif

  return 0;
}
