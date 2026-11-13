# VITASX2 0.79.0 validation — 2026-11-13

Branch: `codex/ee-uncached-aliases-0.79.0`, based on 0.78.0 commit
`1cdb2ffe43aabfa9783415cc925a270e554036d1`.
Application version: `07.90`. Candidate publication remains disabled.

| Check | Local result |
| --- | --- |
| Release CTest | 92/92, no skips/failures; 8.87 s |
| Debug ASan/UBSan CTest | 92/92, no skips/failures; 78.24 s |
| New mandatory EE RAM alias test | 24/24 groups in each profile |
| Unchanged pinned PS2SDK qualification | All earlier/new checkpoints pass in both profiles |
| Ten SDK execution reports | Identical across Debug and Release |
| Upstream sources / SoftFloat / reference vectors | Build-time checks pass |
| Compiler diagnostics / whitespace | No warnings; git diff --check passes |

GCC 14.2.0, CMake 4.4.4 and the pinned Zig 0.13.0 guest compiler. Local
Debug uses `ASAN_OPTIONS=detect_leaks=0` because LeakSanitizer cannot run
under workspace ptrace supervision; ASan and UBSan stay enabled, with
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`. GitHub CI retains its
normal leak checking and independent Debug/Release/Vita builds.

Initial full runs identified historical negative checks that expected the
new RAM windows to be unmapped. Those checks now positively verify shared
RAM bytes and unchanged INTC/GIF/DMA devices, while retaining real holes and
strict hardware KSEG mappings. ROM boundary checks now verify that the next
instruction at 20000000 fetches RAM, with cross-region spans still rejected.
Both complete suites pass after these explicit contract updates.

## Memory/validation coverage

Only 20000000–21ffffff and 30000000–31ffffff are added to the existing
physical/KSEG RAM views. The lab preconfigures coherent views of the same
32 MiB allocation; no native TLB entries, cache or accelerated bus timing are
implemented. ELF image metadata/overlaps, callback code, argument BSS and
thread stacks share canonical physical addresses. New-view aliases cannot
hide code/argument/descriptor/stack overlap. Guest PCs/pointers and address
fault provenance retain their virtual values.

The 24 groups cover all five views, widths, COP1,128-bit and merge lanes,
code fetch/reuse, alias bounds, BadVAddr/EPC/BD, register-shaped RAM/MMIO
isolation, ROM/HLE/IOP boundaries, all25 cross-alias ELF overlap pairs,
actual root/callback/child execution, stack and argument guards, SIF pointer
arguments, physical DMA fields, real GIF DMA visibility and step/budget/clock
equivalence. Existing370 EE,762 GIF and56 GIF DMA self-test groups also pass.

## Exact unchanged SDK progression

- Raw SetupThread remains at00100eec after11349 instructions; copied work
  hash fb32452b, BAL/NOP and the absent-peer50000-instruction wait remain.
- Original CACHE and first SIF submission checkpoints are unchanged.
  INIT_CMD opt=0 still queues32 bytes with hash b3c480ba and handle1.
- The original alias LW at00105fd0 (8c430010) now executes; next PC00105fd4
  after50155 instructions, with zero native exceptions or fault address.
- Guest code initializes all32 RPC table entries through pointer20123f00,
  then sends INIT_CMD opt=1: source00123f40, destination18000,16 actual
  bytes, attributes44, hash c613dac6 and handle2.
- A bounded observation ends at60122 EE instructions, next PC00107e48 in
  sceSifGetSreg, after the original last opcode00042080. The original branch
  at sceSifInitRpc+170 polls sreg0. Sreg0/RPCINIT remain zero, both requests
  are pending, and there are no native exceptions or graphics transfers.
- The explicit SIF1 consumer delivers requests1/2 in FIFO order. Decoded
  IOP fixture code loads the eight first-packet words and the four RPC
  request words before destination reuse. IOP reaches27 instructions and
  zero exceptions. Independent Python checks compare original SDK symbols,
  exact opcodes, table count/initialization and every payload word/hash.
- After both actual requests have been delivered, another1000 EE
  instructions still wait:61122 counted instructions, sreg0/RPCINIT zero,
  no new syscall/graphics/exception, two completed sends and48 delivered
  bytes. Request receipt is not treated as a server response.

The source/archive hashes are checked before rebuilding the original sample.
The PS2DEV archive SHA256 remains
`c8e5dedccf62084d476894e88cd0451b57f1ed288e741eb3c1263010aaffc028`;
the independent freestanding guest SHA256 remains
`6791aa24adefe05fe84174e93719410fbf07dfc0c882e0e9ee21abe3c6716ffa`.
No SDK source, EE PC/opcode or guest packet byte is patched by fixture setup.
Output ELF file hashes can differ because of embedded debug paths; the ten
execution reports are identical. Each provenance records its exact ELF.

`main` is still unreached. Native SIF DMA scheduling, an IOP SIFCMD server
and the actual return reply remain future work. CI uploads all earlier and
new alias/RPC-delivery/still-waiting reports, builds and validates an
intermediate VPK, and keeps candidate publication disabled. No manual Vita
test is selected.

Contract: [EE_RAM_ALIASES](../docs/EE_RAM_ALIASES.md).
