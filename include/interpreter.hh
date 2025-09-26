#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "display.hh"
#include "instruction.hh"
#include "jit.hh"
#include "memory.hh"

namespace chip8 {

struct Registers {
    Word  pc;
    Nibble sp;
    std::array<Nibble, 16> v;
    Word  i;
    Nibble delay_timer;
    Nibble sound_timer;
};

struct CPU_Pimpl {
    Word next_instructions_impl(
        Registers& regs, Memory& memory, Display& display,
        std::vector<Word>& stack,
        bool& waiting_keypress, bool lsm);
};

template<bool LegacyShiftMode = false>
class CPU {
    std::shared_ptr<Display> display;
    std::shared_ptr<Memory>  memory;
    CPU_Pimpl                pimpl;

    jit::JITTable jit_table;
    std::unique_ptr<jit::JITManager> jit_manager;
    std::array<uint32_t, MEMORY_SIZE / 2> exec_counts{};
    std::array<bool,     MEMORY_SIZE / 2> jit_submitted{};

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
        jit_manager = std::make_unique<jit::JITManager>(
            jit_table, *this->memory);
    }

    void set_pc(uint16_t start) { registers.pc = start; }

    void reset() {
        stack.clear();
        registers     = {};
        exec_counts.fill(0);
        jit_submitted.fill(false);
    }

    void next_instruction() {
        const Word pc = registers.pc;

        if (auto fn = jit_table.load(pc); fn != nullptr) {
            std::clog << "[JIT] exec  0x" << std::hex << pc << std::dec << "\n";
            fn(&registers, memory->data());
            std::clog << "[JIT] done  0x" << std::hex << pc
                      << " (pc now 0x" << registers.pc << ")" << std::dec << "\n";
            return;
        }

        pimpl.next_instructions_impl(
            registers, *memory, *display, stack,
            waiting_keypress, LegacyShiftMode);

        const size_t idx = pc / 2;
        if (idx < MEMORY_SIZE / 2 && !jit_submitted[idx]) {
            if (++exec_counts[idx] >= jit::JIT_THRESHOLD) {
                jit_submitted[idx] = true;
                jit_manager->submit(pc, LegacyShiftMode);
            }
        }
    }
};

using DefaultCPU = CPU<false>;

} // namespace chip8
