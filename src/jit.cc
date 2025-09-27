#include <llvm/ExecutionEngine/Orc/ExecutionUtils.h>
#include <llvm/ExecutionEngine/Orc/LLJIT.h>
#include <llvm/ExecutionEngine/Orc/ThreadSafeModule.h>
#include <llvm/IR/BasicBlock.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/Error.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/raw_ostream.h>

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <vector>

#include "../include/config.hh"
#include "../include/instruction.hh"
#include "../include/interpreter.hh"
#include "../include/jit.hh"

namespace {

const size_t PC_OFF = __builtin_offsetof(chip8::Registers, pc);
const size_t V_OFF  = __builtin_offsetof(chip8::Registers, v);
const size_t I_OFF  = __builtin_offsetof(chip8::Registers, i);

bool is_jitable(const chip8::Instruction& ins) noexcept {
    using namespace chip8;
    const uint8_t op = ins.opnibble();
    const uint8_t nn = ins.nn();

    switch (op) {
        case 0x6: case 0x7: case 0xA: case 0xC:
            return true;

        case 0x8:
            switch (ins.n3()) {
                case 0x0: case 0x1: case 0x2: case 0x3:
                case 0x4: case 0x5: case 0x6: case 0x7: case 0xE:
                    return true;
                default: return false;
            }

        case 0xF:
            switch (nn) {
                case 0x1E: case 0x29: case 0x33: case 0x55: case 0x65:
                    return true;
                default: return false;
            }

        default: return false;
    }
}

chip8::jit::JITFunc compile_trace(
    llvm::orc::LLJIT& jit,
    chip8::Word        start_pc,
    const uint8_t*     mem_buf,
    chip8::Word&       end_pc,
    bool               lsm,        // legacy shift mode
    uint64_t           trace_id)
{
    using namespace chip8;

    struct Entry { Word addr; Instruction instr; };
    std::vector<Entry> trace;
    trace.reserve(32);

    Word pc = start_pc;
    while (pc + 1 < MEMORY_SIZE && trace.size() < chip8::jit::MAX_TRACE_LENGTH) {
        Word raw = static_cast<Word>((mem_buf[pc] << 8) | mem_buf[pc + 1]);
        if (raw == chip8::jit::JITCALL) break; // already patched
        Instruction ins(raw);
        if (!is_jitable(ins)) break;
        trace.push_back({pc, ins});
        pc += 2;
    }
    end_pc = pc;

    if (trace.empty()) return nullptr;

    auto ctx = std::make_unique<llvm::LLVMContext>();
    auto& c  = *ctx;
    auto mod = std::make_unique<llvm::Module>("chip8_jit", c);

    const std::string fname = "chip8_jit_" + std::to_string(trace_id);

    auto* i8_ty   = llvm::Type::getInt8Ty(c);
    auto* i16_ty  = llvm::Type::getInt16Ty(c);
    auto* i32_ty  = llvm::Type::getInt32Ty(c);
    auto* i64_ty  = llvm::Type::getInt64Ty(c);
    auto* void_ty = llvm::Type::getVoidTy(c);
    auto* ptr_ty  = llvm::PointerType::get(c, 0);

    auto* fn_ty = llvm::FunctionType::get(void_ty, {ptr_ty, ptr_ty}, false);
    auto* fn = llvm::Function::Create(
        fn_ty, llvm::Function::ExternalLinkage, fname, *mod);
    fn->setCallingConv(llvm::CallingConv::C);

    auto* entry_bb = llvm::BasicBlock::Create(c, "entry", fn);
    llvm::IRBuilder<> ir(entry_bb);

    llvm::Value* regs_arg = fn->getArg(0);
    llvm::Value* mem_arg  = fn->getArg(1);
    regs_arg->setName("regs");
    mem_arg->setName("mem");

    auto byte_gep = [&](llvm::Value* base, uint64_t off) -> llvm::Value* {
        if (off == 0) return base;
        return ir.CreateGEP(i8_ty, base, ir.getInt64(off));
    };

    auto vx_ptr = [&](uint8_t x) { return byte_gep(regs_arg, V_OFF + x); };
    auto vy_ptr = [&](uint8_t y) { return byte_gep(regs_arg, V_OFF + y); };
    auto vf_ptr = [&]()          { return byte_gep(regs_arg, V_OFF + 0xF); };
    auto vi_ptr = [&]()          { return byte_gep(regs_arg, I_OFF); };

    auto load8  = [&](llvm::Value* ptr) -> llvm::Value* {
        return ir.CreateLoad(i8_ty, ptr);
    };
    auto store8 = [&](llvm::Value* val, llvm::Value* ptr) {
        ir.CreateStore(val, ptr);
    };

    auto load16  = [&](llvm::Value* ptr) -> llvm::Value* {
        return ir.CreateAlignedLoad(i16_ty, ptr, llvm::Align(1));
    };
    auto store16 = [&](llvm::Value* val, llvm::Value* ptr) {
        ir.CreateAlignedStore(val, ptr, llvm::Align(1));
    };

    for (const auto& [addr, ins] : trace) {
        const uint8_t  op  = ins.opnibble();
        const uint8_t  x   = ins.n1();
        const uint8_t  y   = ins.n2();
        const uint8_t  n   = ins.n3();
        const uint8_t  nn  = ins.nn();
        const uint16_t nnn = ins.nnn();

        switch (op) {

            case 0x6: {
                store8(ir.getInt8(nn), vx_ptr(x));
                break;
            }

            case 0x7: {
                auto* vx  = load8(vx_ptr(x));
                auto* res = ir.CreateAdd(vx, ir.getInt8(nn));
                store8(res, vx_ptr(x));
                break;
            }

            case 0x8: {
                switch (n) {

                    case 0x0: { // VX = VY
                        store8(load8(vy_ptr(y)), vx_ptr(x));
                        break;
                    }
                    case 0x1: { // VX |= VY
                        auto* vx = load8(vx_ptr(x));
                        auto* vy = load8(vy_ptr(y));
                        store8(ir.CreateOr(vx, vy), vx_ptr(x));
                        break;
                    }
                    case 0x2: { // VX &= VY
                        auto* vx = load8(vx_ptr(x));
                        auto* vy = load8(vy_ptr(y));
                        store8(ir.CreateAnd(vx, vy), vx_ptr(x));
                        break;
                    }
                    case 0x3: { // VX ^= VY
                        auto* vx = load8(vx_ptr(x));
                        auto* vy = load8(vy_ptr(y));
                        store8(ir.CreateXor(vx, vy), vx_ptr(x));
                        break;
                    }
                    case 0x4: {
                        // VX += VY ;  VF = carry
                        auto* vxe  = ir.CreateZExt(load8(vx_ptr(x)), i16_ty);
                        auto* vye  = ir.CreateZExt(load8(vy_ptr(y)), i16_ty);
                        auto* sum  = ir.CreateAdd(vxe, vye);
                        auto* cmp  = ir.CreateICmpUGE(sum, ir.getInt16(256));
                        auto* flag = ir.CreateZExt(cmp, i8_ty);
                        auto* res  = ir.CreateTrunc(sum, i8_ty);
                        store8(res,  vx_ptr(x));
                        store8(flag, vf_ptr());
                        break;
                    }
                    case 0x5: {
                        // VX -= VY ;  VF = (VX >= VY) before subtraction
                        auto* vx   = load8(vx_ptr(x));
                        auto* vy   = load8(vy_ptr(y));
                        auto* cmp  = ir.CreateICmpUGE(vx, vy);
                        auto* flag = ir.CreateZExt(cmp, i8_ty);
                        auto* res  = ir.CreateSub(vx, vy);
                        store8(res,  vx_ptr(x));
                        store8(flag, vf_ptr());
                        break;
                    }
                    case 0x6: {
                        // VX >>= 1 ;  VF = old LSB
                        if (lsm) store8(load8(vy_ptr(y)), vx_ptr(x));
                        auto* vx      = load8(vx_ptr(x));
                        auto* lsb     = ir.CreateAnd(vx, ir.getInt8(1));
                        auto* shifted = ir.CreateLShr(vx, ir.getInt8(1));
                        store8(shifted, vx_ptr(x));
                        store8(lsb,    vf_ptr());
                        break;
                    }
                    case 0x7: {
                        // VX = VY - VX ;  VF = (VY >= VX) before subtraction
                        auto* vx   = load8(vx_ptr(x));
                        auto* vy   = load8(vy_ptr(y));
                        auto* cmp  = ir.CreateICmpUGE(vy, vx);
                        auto* flag = ir.CreateZExt(cmp, i8_ty);
                        auto* res  = ir.CreateSub(vy, vx);
                        store8(res,  vx_ptr(x));
                        store8(flag, vf_ptr());
                        break;
                    }
                    case 0xE: {
                        // VX <<= 1 ;  VF = old MSB
                        if (lsm) store8(load8(vy_ptr(y)), vx_ptr(x));
                        auto* vx      = load8(vx_ptr(x));
                        auto* msb     = ir.CreateAnd(
                            ir.CreateLShr(vx, ir.getInt8(7)), ir.getInt8(1));
                        auto* shifted = ir.CreateShl(vx, ir.getInt8(1));
                        store8(shifted, vx_ptr(x));
                        store8(msb,    vf_ptr());
                        break;
                    }
                    default: break;
                }
                break;
            }

            case 0xA: {
                store16(ir.getInt16(nnn), vi_ptr());
                break;
            }

            case 0xC: {
                const uint64_t rand_addr =
                    reinterpret_cast<uint64_t>(
                        reinterpret_cast<void*>(&std::rand));
                auto* rand_ft  = llvm::FunctionType::get(i32_ty, {}, false);
                auto* rand_ptr = ir.CreateIntToPtr(
                    llvm::ConstantInt::get(i64_ty, rand_addr), ptr_ty);
                auto* rand_val = ir.CreateCall(rand_ft, rand_ptr, {});
                auto* masked   = ir.CreateAnd(rand_val, ir.getInt32(nn & 0xFF));
                auto* trunc    = ir.CreateTrunc(masked, i8_ty);
                store8(trunc, vx_ptr(x));
                break;
            }

            case 0xF: {
                switch (nn) {

                    case 0x1E: {
                        // I += VX
                        auto* vxe = ir.CreateZExt(load8(vx_ptr(x)), i16_ty);
                        auto* vi  = load16(vi_ptr());
                        store16(ir.CreateAdd(vi, vxe), vi_ptr());
                        break;
                    }
                    case 0x29: {
                        // I = 0x050 + (VX & 0xF) * 5   (font sprite address)
                        auto* vxe    = ir.CreateZExt(load8(vx_ptr(x)), i16_ty);
                        auto* masked = ir.CreateAnd(vxe, ir.getInt16(0xF));
                        auto* mul5   = ir.CreateMul(masked, ir.getInt16(5));
                        auto* addr_v = ir.CreateAdd(mul5, ir.getInt16(0x050));
                        store16(addr_v, vi_ptr());
                        break;
                    }
                    case 0x33: {
                        auto* vx_e = ir.CreateZExt(load8(vx_ptr(x)), i32_ty);
                        auto* vi   = ir.CreateZExt(load16(vi_ptr()), i64_ty);

                        auto* hundreds = ir.CreateUDiv(vx_e, ir.getInt32(100));
                        auto* rem100   = ir.CreateURem(vx_e, ir.getInt32(100));
                        auto* tens     = ir.CreateUDiv(rem100, ir.getInt32(10));
                        auto* ones     = ir.CreateURem(rem100, ir.getInt32(10));

                        auto* p0 = ir.CreateGEP(i8_ty, mem_arg, vi);
                        store8(ir.CreateTrunc(hundreds, i8_ty), p0);

                        auto* p1 = ir.CreateGEP(i8_ty, mem_arg,
                            ir.CreateAdd(vi, ir.getInt64(1)));
                        store8(ir.CreateTrunc(tens, i8_ty), p1);

                        auto* p2 = ir.CreateGEP(i8_ty, mem_arg,
                            ir.CreateAdd(vi, ir.getInt64(2)));
                        store8(ir.CreateTrunc(ones, i8_ty), p2);
                        break;
                    }
                    case 0x55: {
                        // Store V0..VX into mem[I .. I+X]
                        auto* vi = ir.CreateZExt(load16(vi_ptr()), i64_ty);
                        for (uint8_t i = 0; i <= x; i++) {
                            auto* pi = ir.CreateGEP(i8_ty, mem_arg,
                                ir.CreateAdd(vi, ir.getInt64(i)));
                            store8(load8(vx_ptr(i)), pi);
                        }
                        break;
                    }
                    case 0x65: {
                        // Load V0..VX from mem[I .. I+X]
                        auto* vi = ir.CreateZExt(load16(vi_ptr()), i64_ty);
                        for (uint8_t i = 0; i <= x; i++) {
                            auto* pi = ir.CreateGEP(i8_ty, mem_arg,
                                ir.CreateAdd(vi, ir.getInt64(i)));
                            store8(load8(pi), vx_ptr(i));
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

    auto* pc_ptr_val = byte_gep(regs_arg, PC_OFF);
    store16(ir.getInt16(end_pc), pc_ptr_val);
    ir.CreateRetVoid();

    if (llvm::verifyModule(*mod, &llvm::errs())) {
        llvm::errs() << "[JIT] IR verification failed for " << fname << "\n";
        return nullptr;
    }

    auto tsm = llvm::orc::ThreadSafeModule(std::move(mod), std::move(ctx));
    if (auto err = jit.addIRModule(std::move(tsm))) {
        llvm::errs() << "[JIT] addIRModule: "
                     << llvm::toString(std::move(err)) << "\n";
        return nullptr;
    }

    auto sym = jit.lookup(fname);
    if (!sym) {
        llvm::errs() << "[JIT] lookup failed: "
                     << llvm::toString(sym.takeError()) << "\n";
        return nullptr;
    }

    return reinterpret_cast<chip8::jit::JITFunc>(sym->getValue());
}

} // anonymous namespace


namespace chip8::jit {


struct JITManager::Impl {
    std::unique_ptr<llvm::orc::LLJIT> jit;
    std::atomic<uint64_t>             next_id{0};

    Impl() {
        llvm::InitializeNativeTarget();
        llvm::InitializeNativeTargetAsmPrinter();

        auto jit_or = llvm::orc::LLJITBuilder().create();
        if (!jit_or) {
            llvm::errs() << "[JIT] LLJIT creation failed: "
                         << llvm::toString(jit_or.takeError()) << "\n";
            std::abort();
        }
        jit = std::move(*jit_or);

        auto gen = llvm::orc::DynamicLibrarySearchGenerator::GetForCurrentProcess(
            jit->getDataLayout().getGlobalPrefix());
        if (!gen) {
            llvm::errs() << "[JIT] DynamicLibrarySearchGenerator: "
                         << llvm::toString(gen.takeError()) << "\n";
            std::abort();
        }
        jit->getMainJITDylib().addGenerator(std::move(*gen));
    }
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
        queue.push_back({0, false, /*stop=*/true});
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
        const uint64_t id = impl->next_id.fetch_add(1, std::memory_order_relaxed);

        JITFunc fn = compile_trace(
            *impl->jit,
            order.start_pc,
            memory.data(),
            end_pc,
            order.legacy_shift_mode,
            id
        );

        if (fn) {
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
