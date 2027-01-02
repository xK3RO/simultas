// An LLVM pass that adds a call before every access to memory that threads can share,
// and one before every barrier. runtime.h lists the calls.
#include "llvm/Analysis/ValueTracking.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/IR/Module.h"
#include "llvm/Passes/PassBuilder.h"
#if __has_include("llvm/Plugins/PassPlugin.h")
#include "llvm/Plugins/PassPlugin.h"  // LLVM 22 and newer
#else
#include "llvm/Passes/PassPlugin.h"
#endif
#include "llvm/Support/raw_ostream.h"

#include "shadow.h"

using namespace llvm;

namespace {

// AMD's address spaces: https://llvm.org/docs/AMDGPUUsage.html#address-spaces
// A pointer in the flat space can point to any of the others.
enum Space { FLAT = 0, GLOBAL = 1, LOCAL = 3 };

struct Place {
    Instruction *before;
    Value *pointer;
    Value *bytes;
    int kind;
};

bool shared(const Value *pointer) {
    unsigned space = pointer->getType()->getPointerAddressSpace();
    // Memory made by the function itself is private to its thread.
    return (space == FLAT || space == GLOBAL || space == LOCAL) && !isa<AllocaInst>(getUnderlyingObject(pointer));
}

void add_place(std::vector<Place> &places, Instruction &at, Value *pointer, Value *bytes, int kind) {
    if (shared(pointer)) {
        places.push_back({&at, pointer, bytes, kind});
    }
}

Value *size_of(Instruction &at, Type *type) {
    uint64_t bytes = at.getModule()->getDataLayout().getTypeStoreSize(type);
    return ConstantInt::get(Type::getInt64Ty(at.getContext()), bytes);
}

// Atomics can also set an order between threads. A lock is made of those.
int order_of(const Instruction &at) {
    AtomicOrdering order = AtomicOrdering::NotAtomic;
    if (auto *load = dyn_cast<LoadInst>(&at)) {
        order = load->getOrdering();
    } else if (auto *store = dyn_cast<StoreInst>(&at)) {
        order = store->getOrdering();
    } else if (auto *change = dyn_cast<AtomicRMWInst>(&at)) {
        order = change->getOrdering();
    } else if (auto *swap = dyn_cast<AtomicCmpXchgInst>(&at)) {
        order = swap->getSuccessOrdering();
    } else if (auto *fence = dyn_cast<FenceInst>(&at)) {
        order = fence->getOrdering();
    }
    bool acquire = isAcquireOrStronger(order) && !isa<StoreInst>(at);
    bool release = isReleaseOrStronger(order) && !isa<LoadInst>(at);
    return (acquire ? simultas::ACQUIRE : 0) | (release ? simultas::RELEASE : 0);
}

// Is it only for the threads of one workgroup? AMD's names are in the same document as the
// address spaces. The smaller scopes, for fewer threads, are treated as this one. The
// processor has no such scope, so there kernel.h tells cpu.cpp.
bool in_workgroup(const Instruction &at) {
    std::optional<SyncScope::ID> scope = getAtomicSyncScopeID(&at);
    SmallVector<StringRef> names;
    at.getContext().getSyncScopeNames(names);
    StringRef name = scope ? names[*scope] : "";
    return name.starts_with("workgroup") || name.starts_with("wavefront") || name.starts_with("singlethread");
}

int scope_of(const Instruction &at) {
    return in_workgroup(at) ? simultas::WORKGROUP : 0;
}

void find_accesses(std::vector<Place> &places, Instruction &at) {
    using namespace simultas;
    int atomic = at.isAtomic() ? ATOMIC | order_of(at) | scope_of(at) : 0;
    if (auto *load = dyn_cast<LoadInst>(&at)) {
        add_place(places, at, load->getPointerOperand(), size_of(at, load->getType()), READ | atomic);
    } else if (auto *store = dyn_cast<StoreInst>(&at)) {
        Type *type = store->getValueOperand()->getType();
        add_place(places, at, store->getPointerOperand(), size_of(at, type), WRITE | atomic);
    } else if (auto *change = dyn_cast<AtomicRMWInst>(&at)) {
        Type *type = change->getValOperand()->getType();
        add_place(places, at, change->getPointerOperand(), size_of(at, type), WRITE | CHANGE | atomic);
    } else if (auto *swap = dyn_cast<AtomicCmpXchgInst>(&at)) {
        Type *type = swap->getNewValOperand()->getType();
        add_place(places, at, swap->getPointerOperand(), size_of(at, type), WRITE | CHANGE | atomic);
    } else if (auto *fill = dyn_cast<MemIntrinsic>(&at)) {  // memset, memcpy and memmove
        if (auto *copy = dyn_cast<MemTransferInst>(fill)) {
            add_place(places, at, copy->getRawSource(), copy->getLength(), READ);
        }
        add_place(places, at, fill->getRawDest(), fill->getLength(), WRITE);
    }
}

bool is_barrier(const Instruction &at) {
    auto *call = dyn_cast<CallBase>(&at);
    const Function *called = call ? call->getCalledFunction() : nullptr;
    // The second name is the barrier of cpu.cpp, which runs kernels without a graphics card.
    return called && (called->getName().starts_with("llvm.amdgcn.s.barrier") ||
                      called->getName() == "simultas_cpu_barrier");
}

// Code that can use memory without the pass seeing how. Most often a function that is only
// declared here, so its code never went through the pass.
std::string unknown_code(const Instruction &at) {
    auto *call = dyn_cast<CallBase>(&at);
    if (!call || is_barrier(at) || call->doesNotAccessMemory() || isa<MemIntrinsic>(call)) {
        return "";
    }
    if (call->isInlineAsm()) {
        return "assembly";
    }
    const Function *called = call->getCalledFunction();
    if (!called) {
        return "a function pointer";
    }
    bool harmless = called->onlyAccessesInaccessibleMemory() || isa<DbgInfoIntrinsic>(call) ||
                    called->getName().starts_with("simultas_") ||
                    called->getName().starts_with("llvm.lifetime");
    return harmless || !called->isDeclaration() ? "" : called->getName().str();
}

std::string file_and_line(const DILocation *line) {
    if (line->getLine() == 0) {
        // The compiler merged two lines into one instruction, so neither is right.
        return (line->getFilename() + " (merged lines in " + line->getSubprogramLinkageName() + ")").str();
    }
    return (line->getFilename() + ":" + Twine(line->getLine())).str();
}

// A small function is often copied into its caller, so name the caller too.
std::string name_of(const DebugLoc &debug) {
    if (!debug) {
        return "unknown line";
    }
    const DILocation *line = debug.get();
    std::string name = file_and_line(line);
    while ((line = line->getInlinedAt())) {
        name += " called from " + file_and_line(line);
    }
    return name;
}

class Simultas : public PassInfoMixin<Simultas> {
public:
    PreservedAnalyses run(Module &module, ModuleAnalysisManager &) {
        for (Function &function : module) {
            if (!function.isDeclaration() && !function.getName().starts_with("__simultas_")) {
                change(function);
            }
        }
        return PreservedAnalyses::none();
    }

    static bool isRequired() {
        return true;
    }

private:
    static void change(Function &function) {
        std::vector<Place> places;
        std::vector<Instruction *> barriers, fences;
        for (Instruction &at : instructions(function)) {
            find_accesses(places, at);
            std::string unknown = unknown_code(at);
            if (!unknown.empty()) {
                errs() << "simultas: not checked: " << unknown << " at " << name_of(at.getDebugLoc()) << "\n";
            }
            if (is_barrier(at)) {
                barriers.push_back(&at);
            }
            // A fence for a single thread only holds back the compiler, not the card.
            auto *fence = dyn_cast<FenceInst>(&at);
            if (fence && fence->getSyncScopeID() != SyncScope::SingleThread) {
                fences.push_back(fence);
            }
        }
        int saved = join_checks(places);
        for (const Place &place : places) {
            add_check(place);
        }
        for (Instruction *barrier : barriers) {
            add_barrier(barrier);
        }
        for (Instruction *fence : fences) {
            add_fence(fence);
        }
        if (!places.empty()) {
            report(function, places, barriers.size(), saved);
        }
    }

    // For something like data[i] += 1, only check the write. Whatever races with the read
    // races with the write too, because they are in the same phase. Returns how many
    // checks that saves.
    static int join_checks(std::vector<Place> &places) {
        std::vector<Place> kept;
        for (const Place &place : places) {
            if (!kept.empty() && same_statement(kept.back(), place) && covers(place.kind, kept.back().kind)) {
                kept.back().kind = place.kind;
            } else {
                kept.push_back(place);
            }
        }
        int saved = places.size() - kept.size();
        places = kept;
        return saved;
    }

    static bool same_statement(const Place &first, const Place &second) {
        if ((first.kind | second.kind) & simultas::ATOMIC) {
            return false;
        }
        const DebugLoc &one = first.before->getDebugLoc(), &two = second.before->getDebugLoc();
        if (first.pointer != second.pointer || first.bytes != second.bytes || !one || !two ||
            first.before->getParent() != second.before->getParent() || one.getLine() != two.getLine()) {
            return false;
        }
        for (Instruction *at = first.before; at != second.before; at = at->getNextNode()) {
            if (at->isAtomic() || is_barrier(*at) || (isa<CallBase>(at) && !isa<IntrinsicInst>(at))) {
                return false;  // the order between threads can change here
            }
        }
        return true;
    }

    // Does everything that races with an access of the old kind race with the new one too?
    static bool covers(int kind, int old) {
        for (int other = 0; other < 4; other++) {
            // Neither is atomic here, so it doesn't matter which workgroup they are in.
            if (simultas::conflict(other, old, true) && !simultas::conflict(other, kind, true)) {
                return false;
            }
        }
        return true;
    }

    static void add_check(const Place &place) {
        IRBuilder<> build(place.before);
        Type *pointer = build.getPtrTy();
        Module *module = place.before->getModule();
        FunctionCallee check = module->getOrInsertFunction(
            "__simultas_access", build.getVoidTy(), pointer, build.getInt64Ty(), build.getInt32Ty(), pointer);
        Value *where = build.CreateGlobalString(name_of(place.before->getDebugLoc()), "simultas.where");
        build.CreateCall(check, {build.CreateAddrSpaceCast(place.pointer, pointer),
                                 build.CreateZExtOrTrunc(place.bytes, build.getInt64Ty()),
                                 build.getInt32(place.kind),
                                 build.CreateAddrSpaceCast(where, pointer)});
    }

    static void add_barrier(Instruction *barrier) {
        IRBuilder<> build(barrier);
        Type *pointer = build.getPtrTy();
        FunctionCallee reached = barrier->getModule()->getOrInsertFunction(
            "__simultas_barrier", build.getVoidTy(), pointer);
        Value *where = build.CreateGlobalString(name_of(barrier->getDebugLoc()), "simultas.where");
        build.CreateCall(reached, build.CreateAddrSpaceCast(where, pointer));
    }

    static void add_fence(Instruction *fence) {
        IRBuilder<> build(fence);
        FunctionCallee reached = fence->getModule()->getOrInsertFunction(
            "__simultas_fence", build.getVoidTy(), build.getInt32Ty());
        build.CreateCall(reached, build.getInt32(order_of(*fence) | scope_of(*fence)));
    }

    static void report(const Function &function, const std::vector<Place> &places, size_t barriers, int saved) {
        int reads = 0, writes = 0, atomics = 0;
        for (const Place &place : places) {
            (place.kind & simultas::ATOMIC ? atomics : place.kind & simultas::WRITE ? writes : reads)++;
        }
        errs() << "simultas: " << function.getName() << ": " << reads << " reads, " << writes
               << " writes, " << atomics << " atomics, " << barriers << " barriers, " << saved << " joined\n";
    }
};

}  // namespace

extern "C" LLVM_ATTRIBUTE_WEAK PassPluginLibraryInfo llvmGetPassPluginInfo() {
    return {LLVM_PLUGIN_API_VERSION, "simultas", "1", [](PassBuilder &builder) {
        // Last, so the checks don't stop the compiler from improving the program.
        builder.registerOptimizerLastEPCallback([](ModulePassManager &passes, auto...) {
            passes.addPass(Simultas());
        });
    }};
}
