#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

#include "instruction.hh"
#include "memory.hh"

namespace chip8 {

struct Registers;

}

namespace chip8::jit {

// register, raw memory buf
using JITFunc = void (*)(chip8::Registers*, uint8_t*);

// threshold on execution count
constexpr uint32_t JIT_THRESHOLD = 50;

// max how many instructions in 1 trace
constexpr size_t MAX_TRACE_LENGTH = 64;

constexpr chip8::Word JITCALL = 0xFFFF;

class JITTable {
    static constexpr size_t TABLE_SIZE = chip8::MEMORY_SIZE / 2;
    std::array<std::atomic<void*>, TABLE_SIZE> table;

public:
    JITTable() noexcept {
        for (auto& e : table) e.store(0, std::memory_order_relaxed);
    }

    void store(chip8::Word pc, JITFunc fn) noexcept {
        if (pc / 2 < TABLE_SIZE)
            table[pc / 2].store(reinterpret_cast<void*>(fn),
                                std::memory_order_release);
    }

    JITFunc load(chip8::Word pc) const noexcept {
        if (pc / 2 >= TABLE_SIZE) return nullptr;
        return reinterpret_cast<JITFunc>(
            table[pc / 2].load(std::memory_order_acquire));
    }
};

struct JITifyOrder {
    chip8::Word start_pc;
    bool        legacy_shift_mode;
    bool        stop; // poison pill
};

class JITManager {
    struct Impl;

    std::unique_ptr<Impl> impl;
    std::deque<JITifyOrder>  queue;
    mutable std::mutex               _mut;
    std::condition_variable  cv;

    std::thread jit_thread;

    JITTable&      table;
    chip8::Memory& memory;

    void thread_func();

public:
    JITManager(JITTable& table, chip8::Memory& memory);
    ~JITManager();

    JITManager(const JITManager&)            = delete;
    JITManager& operator=(const JITManager&) = delete;

    void submit(chip8::Word start_pc, bool legacy_shift_mode);
};

} // namespace chip8::jit
