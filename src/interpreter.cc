#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

#include "../include/interpreter.hh"
#include "../include/config.hh"
#include "../include/input.hh"
#include "../include/jit.hh"

namespace chip8 {

Word CPU_Pimpl::next_instructions_impl(Registers &regs, Memory &memory,
                                       Display &display,
                                       std::vector<Word> &stack,
                                       bool &waiting_keypress, bool lsm) {
  if (waiting_keypress) return 0;

  Instruction opcode = memory.read_instruction(regs.pc);
  regs.pc += 2;

#ifdef DEBUG_MODE
  std::clog << "PC: " << std::hex << (regs.pc - 2) << "  Opcode: " << std::hex
            << (opcode.opnibble() << 12 | opcode.n1() << 8 | opcode.n2() << 4 |
                opcode.n3())
            << std::dec << std::endl;
#endif

  switch (opcode.opnibble()) {
    case 0x0:
      switch (opcode.n2() << 4 | opcode.n3()) {
        case 0xE0:
          // clear display
          display.clear();
          break;
        case 0xEE:
          // return from subroutine
          if (stack.empty()) {
            std::cerr << "Stack underflow lmao" << std::endl;
            std::exit(1);
          }
          regs.pc = stack.back();
          stack.pop_back();
          break;
        default:
          // 0NNN - call machine code routine, ignored in modern interpreters
          break;
      }
      break;

    case 0x1: {
      // 1NNN - jump to NNN
      regs.pc = opcode.nnn();
      break;
    }

    case 0x2: {
      // 2NNN - call subroutine at NNN
      stack.push_back(regs.pc);
      regs.pc = opcode.nnn();
      break;
    }

    case 0x3: {
      // 3XNN - skip if VX == NN
      if (regs.v[opcode.n1()] == opcode.nn()) regs.pc += 2;
      break;
    }

    case 0x4: {
      // 4XNN - skip if VX != NN
      if (regs.v[opcode.n1()] != opcode.nn()) regs.pc += 2;
      break;
    }

    case 0x5: {
      // 5XY0 - skip if VX == VY
      if (regs.v[opcode.n1()] == regs.v[opcode.n2()]) regs.pc += 2;
      break;
    }

    case 0x6:
      // 6XNN - set VX = NN
      regs.v[opcode.n1()] = opcode.nn();
      break;

    case 0x7:
      // 7XNN - VX += NN (no carry flag)
      regs.v[opcode.n1()] += opcode.nn();
      break;

    case 0x8: {
      Nibble x = opcode.n1();
      Nibble y = opcode.n2();
      switch (opcode.n3()) {
        case 0x0:
          regs.v[x] = regs.v[y];
          break;
        case 0x1:
          regs.v[x] |= regs.v[y];
          break;
        case 0x2:
          regs.v[x] &= regs.v[y];
          break;
        case 0x3:
          regs.v[x] ^= regs.v[y];
          break;
        case 0x4: {
          uint16_t sum = static_cast<uint16_t>(regs.v[x]) + regs.v[y];
          regs.v[0xF] = (sum > 0xFF) ? 1 : 0;
          regs.v[x] = static_cast<Nibble>(sum & 0xFF);
          break;
        }
        case 0x5: {
          uint8_t borrow = (regs.v[x] >= regs.v[y]) ? 1 : 0;
          regs.v[x] -= regs.v[y];
          regs.v[0xF] = borrow;
          break;
        }
        case 0x6: {
          if (lsm) regs.v[x] = regs.v[y];
          uint8_t lsb = regs.v[x] & 1;
          regs.v[x] >>= 1;
          regs.v[0xF] = lsb;
          break;
        }
        case 0x7: {
          uint8_t borrow = (regs.v[y] >= regs.v[x]) ? 1 : 0;
          regs.v[x] = regs.v[y] - regs.v[x];
          regs.v[0xF] = borrow;
          break;
        }
        case 0xE: {
          if (lsm) regs.v[x] = regs.v[y];
          uint8_t msb = (regs.v[x] >> 7) & 1;
          regs.v[x] <<= 1;
          regs.v[0xF] = msb;
          break;
        }
        default:
          std::cerr << "Unknown opcode: " << std::hex << opcode.n3() << "\n";
          std::exit(1);
      }
      break;
    }

    case 0x9: {
      // 9XY0 - skip if VX != VY
      if (regs.v[opcode.n1()] != regs.v[opcode.n2()]) regs.pc += 2;
      break;
    }

    case 0xA:
      // ANNN - set I = NNN
      regs.i = opcode.nnn();
      break;

    case 0xB:
      // BNNN - jump to NNN + V0 (or VX in non-legacy)
      regs.pc = opcode.nnn() + regs.v[LEGACY_JUMP_OFFSET ? 0 : opcode.n1()];
      break;

    case 0xC:
      // CXNN - VX = rand() & NN
      regs.v[opcode.n1()] =
          static_cast<Nibble>((std::rand() % 256) & opcode.nn());
      break;

    case 0xD: {
      // DXYN - draw N-byte sprite at (VX, VY)
      std::size_t n = opcode.n3();
      std::vector<Nibble> sprite(n);
      for (std::size_t idx = 0; idx < n; idx++) {
        sprite[idx] = memory.read_nibble(static_cast<Word>(regs.i + idx));
      }
      regs.v[0xF] =
          display.draw_sprite(regs.v[opcode.n1()], regs.v[opcode.n2()], sprite)
              ? 1
              : 0;
      break;
    }

    case 0xE: {
      auto &ksm = chip8KSM::instance();
      int chip8_key = regs.v[opcode.n1()] & 0xF;
      switch (opcode.nn()) {
        case 0x9E:
          // EX9E - skip if key VX is pressed
          if (ksm.get(chip8_key)) regs.pc += 2;
          break;
        case 0xA1:
          // EXA1 - skip if key VX is not pressed
          if (!ksm.get(chip8_key)) regs.pc += 2;
          break;
        default:
          std::cerr << "Unknown 0xE opcode nn: " << std::hex
                    << static_cast<int>(opcode.nn()) << "\n";
          std::exit(1);
      }
      break;
    }

    case 0xF: {
      Nibble x = opcode.n1();
      switch (opcode.nn()) {
        case 0x07:
          // FX07 - VX = delay timer
          regs.v[x] = regs.delay_timer;
          break;
        case 0x0A:
          // FX0A - wait for keypress, store in VX (handled by main loop; rewind
          // PC)
          waiting_keypress = true;
          regs.pc -= 2;
          break;
        case 0x15:
          // FX15 - delay timer = VX
          regs.delay_timer = regs.v[x];
          break;
        case 0x18:
          // FX18 - sound timer = VX
          regs.sound_timer = regs.v[x];
          break;
        case 0x1E: {
// FX1E - I += VX
#ifdef AMIGA_OVERFLOW_FLAGSET
          if (static_cast<int>(regs.i) + static_cast<int>(regs.v[x]) > 0xFFF)
            regs.v[0xF] = 1;
          else
            regs.v[0xF] = 0;
#endif
          regs.i += regs.v[x];
          break;
        }
        case 0x29:
          // FX29 - I = address of font sprite for VX
          regs.i = static_cast<Word>(0x050 + (regs.v[x] & 0xF) * 5);
          break;
        case 0x33: {
          // FX33 - BCD of VX stored at I, I+1, I+2
          uint8_t val = regs.v[x];
          memory.write_nibble(static_cast<Word>(regs.i + 2), val % 10);
          val /= 10;
          memory.write_nibble(static_cast<Word>(regs.i + 1), val % 10);
          val /= 10;
          memory.write_nibble(static_cast<Word>(regs.i), val % 10);
          break;
        }
        case 0x55:
          // FX55 - store V0..VX to memory at I
          for (Nibble i = 0; i <= x; i++)
            memory.write_nibble(static_cast<Word>(regs.i + i), regs.v[i]);
          break;
        case 0x65:
          // FX65 - load V0..VX from memory at I
          for (Nibble i = 0; i <= x; i++)
            regs.v[i] = memory.read_nibble(static_cast<Word>(regs.i + i));
          break;
        case 0xFF:
          std::cerr << "[JIT] JITCALL sentinel reached interpreter at PC 0x"
                    << std::hex << (regs.pc - 2) << " — JIT table miss?\n";
          break;
        default:
          std::cerr << "Unknown 0xF opcode nn: " << std::hex
                    << static_cast<int>(opcode.nn()) << "\n";
          std::exit(1);
      }
      break;
    }

    default:
      std::cerr << "Unknown opcode: " << std::hex << opcode.opnibble() << "\n";
      std::exit(1);
  }

  return static_cast<Word>(opcode.opnibble() << 12 | opcode.n1() << 8 |
                           opcode.n2() << 4 | opcode.n3());
}

}  // namespace chip8
