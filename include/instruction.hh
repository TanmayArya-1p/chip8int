#pragma once
#include <array>
#include <cstdint>
#include "traits.hh"


namespace chip8 {
    inline namespace defs {
        using Word = uint16_t;
        using Nibble = uint8_t;
    }

    inline namespace instruction {

    class Instruction {
        Word opcode;

        public:
        Instruction(const Word& word) : opcode(word) {};

        Nibble opnibble() const {
            // nibble 0
            return static_cast<Nibble>(opcode >> 12);
        }
        Nibble n1() const {
            // nibble 1
            return static_cast<Nibble>((opcode >> 8) & 0xF);
        }
        Nibble n2() const {
            // nibble 2
            return static_cast<Nibble>((opcode >> 4) & 0xF);
        }
        Nibble n3() const {
            //nibble 3
            return static_cast<Nibble>(opcode & 0xF);
        }

        template<size_t X>
        requires utils::is_multiple_v<X, 4>
        std::array<Nibble, X/4> nx() const {
            constexpr std::size_t N = X/4;

            std::array<Nibble, N> ret;
            Word mask = 0xF;
            for(auto i = 0; i < N ; i++) {
                ret[i] = opcode & mask;
                mask <<= 4;
                mask |= 0xF;
            }

            return ret;
        }

        Nibble n() const {
            return static_cast<Nibble>(opcode & 0xF);
        }
        Nibble nn() const {
            return static_cast<Nibble>(opcode & 0xFF);
        }
        Word nnn() const {
            return static_cast<Word>(opcode & 0xFFF);
        }
    };

    } //namespace instruction
} //namespace chip8
