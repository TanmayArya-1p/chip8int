//   rbx = regs ptr   (callee saved)
//   r12 = mem ptr    (callee saved)
//   rax/rcx/rdx/r8/r9 = scratch   caller saved

#include <asmjit/core.h>
#include <asmjit/x86.h>

#include <cstdlib>
#include <cstddef>
#include <iostream>
#include <type_traits>
#include <vector>

#include "../include/config.hh"
#include "../include/interpreter.hh"
#include "../include/instruction.hh"
#include "../include/jit.hh"

namespace {

const size_t PC_OFF = __builtin_offsetof(chip8::Registers, pc);
const size_t V_OFF  = __builtin_offsetof(chip8::Registers, v);
const size_t I_OFF  = __builtin_offsetof(chip8::Registers, i);

bool is_jitable(const chip8::Instruction& ins) noexcept {
    using namespace chip8;
    uint8_t op = ins.opnibble();
    uint8_t nn = ins.nn();

    switch (op) {
        case 0x6: case 0x7: case 0xA: case 0xC:
            // immediate register ops
            return true;

        case 0x8:
            // all arithmetic and logic instructions
            switch (ins.n3()) {
                case 0x0: case 0x1: case 0x2: case 0x3:
                case 0x4: case 0x5: case 0x6: case 0x7: case 0xE:
                    return true;
                default: return false;
            }

        case 0xF:
            // memory / index-register ops
            switch (nn) {
                case 0x1E: case 0x29: case 0x33: case 0x55: case 0x65:
                    return true;
                default: return false;
            }
        default: return false;
    }
}

chip8::jit::JITFunc compile_trace(
    asmjit::JitRuntime& rt,
    chip8::Word         start_pc,
    const uint8_t*      mem_buf,
    chip8::Word&        end_pc,
    bool                lsm)   // legacy shift mode
{
    using namespace chip8;
    using namespace asmjit;
    using namespace asmjit::x86;

    struct Entry { Word addr; Instruction instr; };
    std::vector<Entry> trace;
    trace.reserve(32);

    Word pc = start_pc;
    while (pc + 1 < MEMORY_SIZE && trace.size() < chip8::jit::MAX_TRACE_LENGTH)
    {
        Word raw = static_cast<Word>((mem_buf[pc] << 8) | mem_buf[pc + 1]);
        if (raw == chip8::jit::JITCALL) break; // already jit'd

        Instruction ins(raw);
        if (!is_jitable(ins)) break;
        trace.push_back({pc, ins});
        pc += 2;
    }
    end_pc = pc;

    if (trace.empty()) return nullptr;

    // asmjit stuff now
    CodeHolder code;
    code.init(rt.environment(), rt.cpu_features());
    Assembler a(&code);

    a.push(rbx);
    a.push(r12);
    a.mov(rbx, rdi);   // rbx = register ptr
    a.mov(r12, rsi);   // r12 = mem ptr

    for (const auto& [addr, ins] : trace) {
        const uint8_t op  = ins.opnibble();
        const uint8_t x   = ins.n1();
        const uint8_t y   = ins.n2();
        const uint8_t n   = ins.n3();
        const uint8_t nn  = ins.nn();
        const uint16_t nnn = ins.nnn();

        auto vx_mem   = [&]{ return byte_ptr(rbx, static_cast<int32_t>(V_OFF + x)); };
        auto vy_mem   = [&]{ return byte_ptr(rbx, static_cast<int32_t>(V_OFF + y)); };
        auto vf_mem   = [&]{ return byte_ptr(rbx, static_cast<int32_t>(V_OFF + 0xF)); };
        auto vi_mem   = [&]{ return  word_ptr(rbx, static_cast<int32_t>(I_OFF)); };

        switch (op) {
            case 0x6: {
                a.mov(vx_mem(), nn); // vx = nn
                break;
            }
            case 0x7: {
                a.add(vx_mem(), nn);  // vx += nn
                break;
            }
            case 0x8: {
                switch (n) {
                    case 0x0: {
                        // movzx : move with zero extend
                        a.movzx(eax, vy_mem());
                        // bug fix: you have to move all 32 bits to zero out the upper bits
                        // or else it will stall due to register renaming
                        a.mov(vx_mem(), al);
                        break;
                    }
                    case 0x1: {
                        a.movzx(eax, vy_mem());
                        a.or_(vx_mem(), al); // vx |= vy;
                        break;
                    }
                    case 0x2: {
                        a.movzx(eax, vy_mem());
                        a.and_(vx_mem(), al); // vx &= vy;
                        break;
                    }
                    case 0x3: {
                        a.movzx(eax, vy_mem());
                        a.xor_(vx_mem(), al); // vx ^= vy;
                        break;
                    }
                    case 0x4: {
                        // VX += VY
                        // VF = carry
                        a.movzx(eax, vx_mem());
                        a.movzx(ecx, vy_mem());
                        a.add(eax, ecx); // vx += vy
                        a.xor_(edx, edx); // prep dl to hold the carry

                        a.cmp(eax, 256);
                        a.setae(dl); // dl = carry
                        a.mov(vf_mem(), dl); // VF = dl(carry)
                        a.mov(vx_mem(), al); // VX = sum & 0xFF
                        break;
                    }
                    case 0x5: {
                        // VX -= VY
                        // VF = VX >= VY
                        a.movzx(eax, vx_mem());
                        a.movzx(ecx, vy_mem());
                        a.xor_(edx, edx);// prep to hold the carry

                        a.cmp(eax, ecx);
                        a.setae(dl); // set vf flag

                        a.sub(al, cl);
                        a.mov(vx_mem(), al);
                        a.mov(vf_mem(), dl);
                        break;
                    }
                    case 0x6: {
                        // VX >>= 1
                        // VF = old lsb

                        if (lsm) { // legacy shift mode
                            a.movzx(eax, vy_mem());
                            a.mov(vx_mem(), al);
                        }

                        a.movzx(eax, vx_mem());
                        a.mov(ecx, eax);

                        a.and_(ecx, 1); // ecx = lsb

                        a.shr(al, 1);
                        a.mov(vx_mem(), al); // VX = shifted
                        a.mov(vf_mem(), cl); // VF = lsb
                        break;
                    }
                    case 0x7: {
                        // VX = VY - VX
                        // VF = VY >= VX
                        a.movzx(eax, vx_mem());
                        a.movzx(ecx, vy_mem());

                        a.xor_(edx, edx);
                        a.cmp(ecx, eax);
                        a.setae(dl); // dl = VY >= VX

                        a.sub(cl, al);
                        a.mov(vx_mem(), cl); // VX = VY - VX
                        a.mov(vf_mem(), dl); // VF = dl flag
                        break;
                    }
                    case 0xE: {
                        // VX <<= 1
                        // VF = old msb
                        if (lsm) { // LEGACY SHIFT MODE
                            a.movzx(eax, vy_mem());
                            a.mov(vx_mem(), al);
                        }

                        a.movzx(eax, vx_mem());
                        a.mov(ecx, eax);

                        a.shr(ecx, 7);
                        a.and_(ecx, 1); // ecx = msb

                        a.shl(al, 1);
                        a.mov(vx_mem(), al); // VX = shifted
                        a.mov(vf_mem(), cl); // VF = msb
                        break;
                    }
                    default: break;
                }
                break;
            }
            case 0xA: {
                a.mov(vi_mem(), nnn); // i = nnn;
                break;
            }
            case 0xC: {
                // VX = rand() & NN

                a.sub(rsp, 8); // bug fix: need to align with 16
                // SysV abi requires 16 byte alignment when using call isntru

                uint64_t rand_func = reinterpret_cast<uint64_t>(reinterpret_cast<void*>(&std::rand));

                a.mov(rax, Imm(rand_func));
                a.call(rax); // eax = rand()

                a.add(rsp, 8); // restore stack

                a.and_(eax, static_cast<int32_t>(nn & 0xFF));
                a.mov(vx_mem(), al);
                break;
            }
            case 0xF: {
                switch (nn) {
                    case 0x1E: {
                        // I += VX
                        a.movzx(eax, vx_mem());
                        a.movzx(ecx, vi_mem());

                        a.add(ecx, eax);
                        a.mov(vi_mem(), cx);
                        break;
                    }
                    case 0x29: {
                        // I = 0x050 + (VX & 0xF) * 5
                        // loads the VXth font sprite's address into I
                        a.movzx(eax, vx_mem());
                        a.and_(eax, 0xF);
                        a.imul(eax, eax, 5);
                        a.add(eax, 0x050);
                        a.mov(vi_mem(), ax);
                        break;
                    }
                    case 0x33: {
                        // mem[I]=VX/100, mem[I+1]=(VX%100)/10, mem[I+2]=VX%10
                        a.movzx(eax, vx_mem());   // eax = VX
                        a.movzx(r8d, vi_mem());   // r8 = I

                        // hundreds
                        a.xor_(edx, edx);
                        a.mov(ecx, 100);
                        a.div(ecx); // eax=VX/100, edx=VX%100
                        a.mov(r9d, edx); // save remainder
                        a.mov(byte_ptr(r12, r8, 0, 0), al);

                        // tens / ones
                        a.mov(eax, r9d);
                        a.xor_(edx, edx);
                        a.mov(ecx, 10);
                        a.div(ecx); // eax=tens, edx=ones
                        a.mov(byte_ptr(r12, r8, 0, 1), al);
                        a.mov(byte_ptr(r12, r8, 0, 2), dl);
                        break;
                    }
                    case 0x55: {
                        // store V0..VX to mem[I..I+X]
                        a.movzx(ecx, vi_mem());   // rcx = I
                        for (uint8_t i = 0; i <= x; i++) {
                            a.movzx(eax, byte_ptr(rbx, static_cast<int32_t>(V_OFF + i)));
                            // eax has elem
                            a.mov(byte_ptr(r12, rcx, 0, static_cast<int32_t>(i)), al);
                        }
                        break;
                    }
                    case 0x65: {
                        // load V0..VX from mem[I..I+X]
                        a.movzx(ecx, vi_mem());   // rcx = I
                        for (uint8_t i = 0; i <= x; i++) {
                            a.movzx(eax, byte_ptr(r12, rcx, 0, static_cast<int32_t>(i)));
                            a.mov(byte_ptr(rbx, static_cast<int32_t>(V_OFF + i)), al);
                        }
                        break;
                    }
                    default: break;
                }
                break;
            }
            default: break;
        }
    }

    a.mov(word_ptr(rbx, static_cast<int32_t>(PC_OFF)), static_cast<int32_t>(end_pc));

    // save back the callee saved regs
    a.pop(r12);
    a.pop(rbx);
    a.ret();

    chip8::jit::JITFunc fn = nullptr;
    asmjit::Error err = rt.add(&fn, &code);

    if (err != asmjit::kErrorOk) return nullptr;

    return fn;
}

}


namespace chip8::jit {

struct JITManager::Impl {
    asmjit::JitRuntime runtime;
};

JITManager::JITManager(JITTable& table, chip8::Memory& memory)
    : impl(std::make_unique<Impl>()),
      table(table),
      memory(memory)
{
    jit_thread = std::thread(&JITManager::thread_func, this);
}

JITManager::~JITManager() {
    {
        std::lock_guard<std::mutex> lock(_mut);
        // push poison pill
        queue.push_back({0, false, true});
    }
    cv.notify_one();
    if (jit_thread.joinable()) jit_thread.join();
}

void JITManager::submit(chip8::Word start_pc, bool legacy_shift_mode) {
    {
        std::lock_guard<std::mutex> lock(_mut);
        queue.push_back({start_pc, legacy_shift_mode, /*stop=*/false});
    }
    cv.notify_one();
}

void JITManager::thread_func() {
    while (true) {
        JITifyOrder order;
        {
            std::unique_lock<std::mutex> lock(_mut);
            cv.wait(lock, [this] { return !queue.empty(); });
            order = queue.front();
            queue.pop_front();
        }

        if (order.stop) break;

        chip8::Word end_pc = 0;
        JITFunc fn =
            compile_trace(
                impl->runtime,
                order.start_pc,
                memory.data(),
                end_pc,
                order.legacy_shift_mode
            );

        if (fn) {
            // publish before patch
            table.store(order.start_pc, fn);
            memory.patch_jitcall(order.start_pc);
            std::clog << "[JIT] compiled 0x" << std::hex
                      << order.start_pc << " -> 0x" << end_pc
                      << std::dec << "  (" << (end_pc - order.start_pc) / 2
                      << " insns)\n";
        }
    }
}

} // namespace chip8::jit
