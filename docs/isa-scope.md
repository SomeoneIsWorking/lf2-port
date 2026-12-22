# LF2 x86 JIT scope

This document preserves title-specific instruction evidence that constrains
`shared/x86port`. It is not a translator plan. x86 decode, architectural state,
semantics, interpretation, and JIT emission are owned once by `x86port`; LF2
must not keep a title-local decoder or lifter.

## Evidence source and limit

A historical Ghidra pass over LF2 v2.0a disassembled 70,508 instructions and
observed 92 distinct mnemonics. Its durable aggregate results are summarized
here. The raw-byte export is intentionally neither retained nor a player,
build, install, or launch prerequisite because it can reconstruct game code.

Ghidra covered 93.6% of `.text`, so the census is a measured lower bound, not
proof that an unobserved opcode does not exist. A reachable block at
`0x004450ec` containing `FNSTCW` was missed by the export and already falsified
the stronger interpretation.

These aggregates prioritize emitter coverage without weakening the rule that a
reached unsupported instruction must report its guest PC and bytes. New decoder
evidence comes from the authenticated executable through the JIT harness, not a
checked-in title corpus.

## Observed shape

| Top N mnemonics | Observed coverage |
| --- | --- |
| 10 | 81.95% |
| 20 | 94.24% |
| 30 | 97.23% |
| 50 | 99.50% |
| 60 | 99.81% |

`MOV` accounts for 24,303 observed instructions (34%). The next nine are
`PUSH`, `CMP`, `ADD`, `JNZ`, `CALL`, `LEA`, `JZ`, `POP`, and `JMP`. No observed
LF2 code uses MMX, and only one `MOVAPD` and one `CVTTSD2SI` appeared in the
corpus. These counts guide coverage; they do not authorize an instruction to be
omitted from the runtime.

Other observed pressure points:

| Instruction class | Observed count or fact | JIT implication |
| --- | --- | --- |
| x87 | 2,273 instructions, 25 mnemonics | Full stack, status/control-word, exception, and rounding state belongs in the canonical CPU contract |
| Conditional branches | roughly 9,000 | Flag production/consumption needs block-level differential coverage |
| `PUSHFD` / `POPFD` | 3 / 2 | Complete visible EFLAGS state must round-trip |
| String operations | roughly 285 | Direction flag, REP termination, faults, and partial progress are architectural |
| `DIV` / `IDIV` | 141 | Divide error must be delivered as a named guest exception |
| `CPUID` | 2 | Result is title-visible platform policy, not a guessed host passthrough |

## x87 evidence

The Ghidra corpus observed 1,430 `m64fp` operands, 186 `m32int` operands, five
`m32fp` operands, no `m80fp` memory operand, and 650 register-only forms. That
shows LF2 stores most observed floating-point state as double precision, but it
does not prove transient 80-bit precision is irrelevant or that the unseen
6.4% contains no other form.

The prior title-local implementation used host `double` and found real operand-
direction and save-image bugs through hardware differential testing. Preserve
the facts, not that implementation:

- `DC`/`DE` register forms of `FSUB`/`FDIV` reverse different operands than the
  corresponding `D8` forms;
- an FSAVE image's value slots are in logical stack order while the tag word is
  indexed by physical register; and
- the reachable CRT reads an x87 control word and expects masked exceptions.

`x86port` is now the semantic owner. Its JIT and test interpreter must agree on
the full x87 state, and the independent Wine/hardware leg decides title
faithfulness. LF2 must not retain a second `double`-based x87 authority after
migration.

## Flag evidence

The retired title-local differential exposed an ADC/SBB carry bug and an
unsequenced FPU pop/store bug. The durable lesson is that every input consumed
by the semantic model must vary, and undefined-but-observable flags must be
compared against the chosen oracle.

The product uses `x86port`'s one flag model. LF2-specific tests may feed real
title encodings into that production model, but they may not duplicate flag
formulas or retain the old decoder/lifter as an oracle.

## First title discriminator

The first bounded LF2 JIT test executes guest `0x004031b0` from the
authenticated image with `ECX=0x00458440` and return sentinel `0x004462e0`.
`docs/migration.md` defines the complete state comparison. Explicit
interpreter mode is linked only into that separately built test target; the
product itself never selects it. Any bounded product fallback is reason-coded,
counted, and excluded from gameplay/performance evidence.

## Coverage and refusal reporting

For every LF2 diagnostic, report at minimum:

- bytes/blocks offered to decode and how many decoded or refused;
- distinct instructions translated, block entries, cache hits, and
  invalidations;
- instructions implemented as native JIT emission versus bounded fallback,
  including the fallback reason and covered instruction count;
- the exact first unsupported guest PC and bytes; and
- test-interpreter blocks checked, skipped, and divergent in diagnostic builds.

A run that reports no translated blocks, an omitted corpus, or an unreported
skip is not evidence.

## State scan

`uv run --frozen python tools/routes/jit_scan.py [state ...]` runs each state hidden and
unpaced for 3600 frames and prints its `jit:` stats, its first JIT stop and the screens it
reached (logs in `scratch/jit_scan/`). A refusal stops the run (the direct engine has no
fallback edge), so each state shows at most its first one.

On x86port `a002518` (2026-12-22, x86-64), every state ran with zero refusals and zero cache
flushes, and every scripted press fired:

| State | Blocks entered | Translated blocks / instructions | Reached |
| --- | --- | --- | --- |
| boot (idle mode menu) | 18,344,891 | 1,068 / 6,848 | modemenu |
| stage | 95,841,746 | 4,175 / 21,570 | Stage 1-1 fight |
| stage_team (25,000 frames) | 3,954,093,670 | 5,798 / 29,299 | Stages 1-1 to 1-5, with seven computer allies |
| vs | 78,585,856 | 4,373 / 22,665 | match |
| demo | 1,195,203,812 | 4,825 / 23,944 | six-AI demo match |
| battle | 332,300,036 | 5,028 / 25,849 | army fight through to the Summary |
| championship1 | 77,090,348 | 4,120 / 21,716 | first bout |
| championship2 | 74,080,736 | 4,394 / 23,008 | first bout through to the Winner screen |

A championship1 run of 9,000 frames loses its first bout and goes on to the Winner screen: the game
decides the remaining bouts itself. `stage_team` refills with F7 and only runs right, so it ends
alone at the right edge of 1-5.

Battle and Championship are set up through the game's own steps, which scripted input anchors to
by name (`SETUP_STEP` in `runtime/app/script.c`, from `fn_00432ab0`, `fn_00434ab0` and
`fn_00438b40`). Two defaults matter to a route: "Shuffle the order?" opens on Yes, which shuffles
and asks again, and both Fight! panels open on Reset Random, two rows below Fight!.

## Reference comparison

`tools/routes/oracle_test.py` plays the same scripted state twice, through the JIT and through
x86port's reference interpreter (`lf2_oracle`), and requires the same guest-state digest at every
tenth logic frame. Everything outside the CPU is the same object code, so a difference is an
instruction executed differently. On x86port `a002518` (2026-12-22, x86-64, 3600 frames each):

| State | Instructions compared | Result |
| --- | --- | --- |
| stage | 374,391,236 | same |
| vs | 305,151,272 | same |
| battle | 1,195,015,624 | same |
| championship1 | 295,244,763 | same |
| championship2 | 283,895,461 | same |
| demo | 4,842,352,034 | same |
| stage_team (5,000 frames) | 1,937,926,375 | same |

`--fault N` gets one instruction wrong on purpose; all three tried were detected. In every state no
instruction ran outside the executable's code section and that section never changed.

Limits: the interpreter shares some semantic helpers with the JIT, and x86port's own tests are what
check those against real hardware. A mistake in a shared helper, or in the port's Windows layer,
looks the same on both sides. Nothing here compares with the original game under Windows or Wine.

## Rewritten code

The game does not rewrite its code in any state above. If native code writes into the code section,
`guest_write_pointer` drops the translated blocks there; `test_jit_calls` rewrites a block twice and
checks that the new code runs and its neighbour stays translated.
