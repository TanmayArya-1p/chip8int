#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <type_traits>
#include <vector>

#include "display.hh"
#include "instruction.hh"
#include "interpreter.hh"
#include "memory.hh"
#include "traits.hh"

namespace chip8 {

using DisplayPixels = std::array<std::array<bool, SCREEN_WIDTH>, SCREEN_HEIGHT>;

struct SaveState {
    Registers registers;
    std::array<Nibble, MEMORY_SIZE> memory_data;
    std::vector<Word> stack;
    bool waiting_keypress;
    DisplayPixels pixels;
};

template<size_t N = 16>
requires utils::is_power_of<N, 2>
class SaveStateBuffer {

    std::array<std::optional<SaveState>, N> slots{};
    size_t i   = 0;
    size_t j  = 0;

public:
    constexpr static size_t capacity = N-1;

    template<class U>
    requires std::is_same_v<std::decay_t<U>, SaveState>
    void push(U&& state) {
        slots[j] = std::forward<U>(state);
        j = (j + 1) % (N - 1);
    }

    const SaveState* get(size_t idx) const {
        if (idx >= size()) return nullptr;
        size_t abs_idx = (j + N - 1 - idx) % N;

        return slots[abs_idx].has_value() ? &*slots[abs_idx] : nullptr;
    }

    size_t size() const {
        return (j - i + N) & (N-1);
    }

    bool empty() const { return size() == 0; }
    bool full() const { return size() == N-1; }

};

} // namespace chip8
