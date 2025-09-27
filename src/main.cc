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
#include "../include/savestate.hh"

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

  chip8::SaveStateBuffer saves;

  auto push_save_routine = [&]() {
    chip8::SaveState s;
    s.registers = cpu.registers;
    s.stack = cpu.stack;
    s.waiting_keypress = cpu.waiting_keypress;

    std::copy(memory->data(), memory->data() + chip8::MEMORY_SIZE, s.memory_data.begin());

    s.pixels = display->capture_pixels();
    saves.push(std::move(s));

    #ifdef DEBUG_MODE
        std::clog << "[Save] pushed " << saves.size() << " saves in buffer" << std::endl;
    #endif
  };

  auto restore_save = [&](size_t rel_idx) {
    const chip8::SaveState* s = saves.get(rel_idx);
    if (!s) {
        #ifdef DEBUG_MODE
            std::clog << "[Save] no save at slot " << (rel_idx + 1) << std::endl;
        #endif
      return;
    }
    cpu.registers        = s->registers;
    cpu.stack            = s->stack;
    cpu.waiting_keypress = s->waiting_keypress;
    std::copy(s->memory_data.begin(), s->memory_data.end(), memory->data());
    display->restore_pixels(s->pixels);
    #ifdef DEBUG_MODE
        std::clog << "[Save] restored slot " << (rel_idx + 1) << std::endl;
    #endif
  };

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
      } else if (event.type == SDL_KEYDOWN) {
        SDL_Scancode sc = event.key.keysym.scancode;

        if (sc == SDL_SCANCODE_F5) {
          push_save_routine();
        } else if (sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9) {
          restore_save(static_cast<size_t>(sc - SDL_SCANCODE_KP_1));
        } else if (sc == SDL_SCANCODE_KP_0) {
          restore_save(decltype(saves)::capacity - 1);
        } else {
          bool was_key = chip8::chip8KSM::instance().handle_sdl_event(event);
          if (was_key && cpu.waiting_keypress) {
            cpu.waiting_keypress = false;
            cpu.registers.pc += 2;
          }
        }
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
