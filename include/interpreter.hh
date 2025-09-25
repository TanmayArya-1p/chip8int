#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>
#include "display.hh"
#include "memory.hh"
#include "instruction.hh"

namespace chip8 {

    struct Registers {
        Word pc;
        Nibble sp;
        std::array<Nibble, 16> v;
        Word i;
        Nibble delay_timer;
        Nibble sound_timer;
    };

    struct CPU_Pimpl {
        Word next_instructions_impl(
            Registers& regs, Memory& memory, Display& display,
            std::vector<Word>& stack,
            bool& waiting_keypress, bool lsm
        );
    };

    template<bool LegacyShiftMode = false>
    class CPU {
        private:
            std::shared_ptr<Display> display;
            std::shared_ptr<Memory>  memory;
            CPU_Pimpl pimpl;

        public:
            bool waiting_keypress = false;
            Registers registers{};
            std::vector<Word> stack;

            CPU(std::shared_ptr<Memory> memory, std::shared_ptr<Display> display)
                : display(std::move(display)), memory(std::move(memory))
            {
                this->memory->load_font();
                this->display->clear();
                reset();
            }

            void set_pc(uint16_t start) {
                registers.pc = start;
            }

            void reset() {
                stack.clear();
                registers = {};
            }

            void next_instruction() {
                pimpl.next_instructions_impl(registers, *memory, *display, stack, waiting_keypress, LegacyShiftMode);
            }
    };

    using DefaultCPU = CPU<false>;

} // namespace chip8
