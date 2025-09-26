#include "../include/memory.hh"

#include <fstream>
#include <stdexcept>

namespace chip8 {

Memory::Memory() {
  buffer.fill(0);
  load_font();
}

void Memory::clear() {
  buffer.fill(0);
  load_font();
}

uint8_t Memory::read_nibble(const Word& address) const {
  if (address >= MEMORY_SIZE) throw std::out_of_range("Invalid Address");
  return buffer[address];
}

Word Memory::read_word(const Word& address) const {
  if (address + 1 >= MEMORY_SIZE) throw std::out_of_range("Invalid Address");
  return static_cast<Word>(buffer[address] << 8) | buffer[address + 1];
}

Instruction Memory::read_instruction(const Word& address) const {
  return Instruction(read_word(address));
}

void Memory::write_nibble(const Word& address, const Nibble& value) {
  if (address >= MEMORY_SIZE) throw std::out_of_range("Invalid Address");
  buffer[address] = value;
}

void Memory::write_word(const Word& address, const Word& content) {
  if (address + 1 >= MEMORY_SIZE) throw std::out_of_range("Invalid Address");
  buffer[address] = static_cast<Nibble>(content >> 8);
  buffer[address + 1] = static_cast<Nibble>(content & 0xFF);
}

void Memory::load_font() {
  for (std::size_t i = 0; i < chip8_fontset.size(); i++) {
    buffer[0x050 + i] = static_cast<Nibble>(chip8_fontset[i]);
  }
}

void Memory::load_rom(std::string_view path) {
  std::ifstream rom(path.data(), std::ios::binary);
  if (!rom.is_open()) throw std::runtime_error("failed to open file");

  rom.seekg(0, std::ios::end);
  std::size_t size = static_cast<std::size_t>(rom.tellg());
  rom.seekg(0, std::ios::beg);

  if (size > (MEMORY_SIZE - 0x200))
    throw std::runtime_error("ROM file too large");
  rom.read(reinterpret_cast<char*>(buffer.data() + 0x200),
           static_cast<std::streamsize>(size));
  rom.close();
}

void Memory::patch_jitcall(Word address) {
    if (address + 1 >= MEMORY_SIZE) return;
    buffer[address]     = 0xFF;
    buffer[address + 1] = 0xFF;
}

}  // namespace chip8
