/* The x86port engine interface answered by its reference interpreter. Linked only into lf2_oracle,
 * which is otherwise the product's own object files, so two runs of one input script differ in
 * nothing but how a guest instruction is executed. tools/routes/oracle_test.py compares them. */
#include "decode_cache.h"
#include "exec.h"
#include "guest_memory.h"
#include "jit_engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A JIT step is a block. Interpreted steps are instructions, so a slice gets more of them. */
enum { INSTRUCTIONS_PER_STEP = 64 };

struct X86pJitEngine {
    const X86pMem *memory;
    X86pJitInterceptFn intercept;
    void *intercept_user;
    X86pJitDispatchFn dispatch;
    void *dispatch_user;
    uint64_t instructions;
    uint64_t fault_at; /* ORACLE_FAULT_AT: flip a bit of EAX after this instruction; 0 is never */
    uint64_t outside_code; /* instructions run from anywhere but the program's code section */
    uint8_t *code_at_start;
    X86pDecodeCache decoded;
};

X86pJitEngine *x86p_jit_engine_create(const X86pMem *memory, size_t code_bytes, size_t blocks, char *reason,
                                      unsigned reason_len)
{
    (void)code_bytes;
    (void)blocks;
    X86pJitEngine *engine = calloc(1, sizeof *engine);
    if (!engine) {
        snprintf(reason, reason_len, "no memory for the reference interpreter");
        return NULL;
    }
    engine->memory = memory;
    const char *fault = getenv("ORACLE_FAULT_AT");
    if (fault) engine->fault_at = strtoull(fault, NULL, 10);
    return engine;
}

void x86p_jit_engine_destroy(X86pJitEngine *engine)
{
    if (!engine) return;
    const uint32_t size = guest_code_high - guest_code_low;
    const int unchanged = engine->code_at_start &&
                          memcmp(engine->code_at_start, guest_pointer(guest_code_low, size), size) == 0;
    fprintf(stderr, "oracle: %llu instructions; %llu outside the code section; code section %s\n",
            (unsigned long long)engine->instructions, (unsigned long long)engine->outside_code,
            unchanged ? "unchanged" : "CHANGED");
    free(engine->code_at_start);
    free(engine);
}

void x86p_jit_engine_set_intercept(X86pJitEngine *engine, X86pJitInterceptFn function, void *user)
{
    engine->intercept = function;
    engine->intercept_user = user;
}

void x86p_jit_engine_set_dispatch(X86pJitEngine *engine, X86pJitDispatchFn function, void *user)
{
    engine->dispatch = function;
    engine->dispatch_user = user;
}

/* Interception is asked before every instruction, so there is no block to end early. */
void x86p_jit_engine_set_boundary(X86pJitEngine *engine, X86pJitBoundaryFn function, void *user)
{
    (void)engine;
    (void)function;
    (void)user;
}

/* The decode cache compares the bytes on every hit. */
void x86p_jit_engine_invalidate(X86pJitEngine *engine, uint32_t low, uint32_t high)
{
    (void)engine;
    (void)low;
    (void)high;
}

void x86p_jit_engine_stats(const X86pJitEngine *engine, X86pJitEngineStats *out)
{
    *out = (X86pJitEngineStats){.blocks_entered = engine->instructions};
}

const char *x86p_jit_run_status_name(X86pJitRunStatus status)
{
    return status == kX86pRunBudget ? "budget exhausted" : status == kX86pRunIntercept ? "intercepted" : "stopped";
}

X86pJitRunStatus x86p_jit_engine_run(X86pJitEngine *engine, X86pCpu *cpu, void *run_user, uint64_t max_steps,
                                     char *reason, unsigned reason_len)
{
    if (!engine->code_at_start) {
        const uint32_t size = guest_code_high - guest_code_low;
        engine->code_at_start = malloc(size);
        if (engine->code_at_start) memcpy(engine->code_at_start, guest_pointer(guest_code_low, size), size);
    }
    for (uint64_t left = max_steps * INSTRUCTIONS_PER_STEP; left > 0; --left) {
        if (engine->intercept && engine->intercept(cpu, engine->intercept_user, run_user)) {
            if (engine->dispatch && engine->dispatch(cpu, engine->dispatch_user, run_user) == kX86pDispatchContinue)
                continue;
            return kX86pRunIntercept;
        }
        engine->outside_code += cpu->eip < guest_code_low || cpu->eip >= guest_code_high;
        X86pStepReport report;
        const X86pStepStatus status = x86p_step_cached(cpu, engine->memory, &engine->decoded, &report);
        if (status != kX86pStepOk) {
            snprintf(reason, reason_len, "%s: %s at %08x, address %08x", x86p_step_status_name(status), report.mnemonic,
                     report.eip, report.fault_addr);
            return kX86pRunUnsupported;
        }
        if (++engine->instructions == engine->fault_at) cpu->reg[0] ^= 1;
    }
    return kX86pRunBudget;
}
