#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include "instruction.hh"


namespace chip8 {
    constexpr uint16_t MEMORY_SIZE = 1<<12;

    constexpr std::array<uint8_t,80> chip8_fontset = {
        0xF0, 0x90, 0x90, 0x90, 0xF0, // 0
        0x20, 0x60, 0x20, 0x20, 0x70, // 1
        0xF0, 0x10, 0xF0, 0x80, 0xF0, // 2
        0xF0, 0x10, 0xF0, 0x10, 0xF0, // 3
        0x90, 0x90, 0xF0, 0x10, 0x10, // 4
        0xF0, 0x80, 0xF0, 0x10, 0xF0, // 5
        0xF0, 0x80, 0xF0, 0x90, 0xF0, // 6
        0xF0, 0x10, 0x20, 0x40, 0x40, // 7
        0xF0, 0x90, 0xF0, 0x90, 0xF0, // 8
        0xF0, 0x90, 0xF0, 0x10, 0xF0, // 9
        0xF0, 0x90, 0xF0, 0x90, 0x90, // A
        0xE0, 0x90, 0xE0, 0x90, 0xE0, // B
        0xF0, 0x80, 0x80, 0x80, 0xF0, // C
        0xE0, 0x90, 0x90, 0x90, 0xE0, // D
        0xF0, 0x80, 0xF0, 0x80, 0xF0, // E
        0xF0, 0x80, 0xF0, 0x80, 0x80  // F
    };


    class Memory {
        private:
            std::array<Nibble, MEMORY_SIZE> buffer;
        public:
            Memory();
            void clear();

            Nibble read_nibble(const Word& address) const;
            Word read_word(const Word& address) const;
            Instruction read_instruction(const Word& address) const;

            void write_nibble(const Word& address, const Nibble& value);
            void write_word(const Word& address, const Word& content);

            void load_font();
            void load_rom(std::string_view path);

            uint8_t* data() noexcept { return buffer.data(); }
            const uint8_t* data() const noexcept { return buffer.data(); }

            void patch_jitcall(Word address);
    };
} //namespace chip8
