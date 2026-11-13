# VITASX2 0.78.0 validation — 2026-11-13

Branch: `codex/sif-dma-submit-0.78.0`, based on 0.77.0 commit
`e44b34c5c23493b0b9933ff530327ea258e25b3d`.
Application version: `07.80`. Candidate publication remains disabled.

| Local check | Result |
| --- | --- |
| Release CTest | 91/91, no failures/skips; 8.66s |
| Debug ASan/UBSan CTest | 91/91, no failures/skips; 75.32s |
| Required SIF1 test | 29/29 groups in each profile |
| Pinned unchanged PS2SDK qualification | Every earlier and new checkpoint passes in both profiles |
| Seven SDK execution JSON reports | Identical between Debug and Release |
| Upstream code, SoftFloat and generated reference vectors | Build-time checks pass |
| Compiler diagnostics / whitespace | No warnings; git diff --check passes |

GCC14.2.0, CMake4.4.4 and pinned Zig0.13.0. Local Debug keeps address and
undefined behavior instrumentation enabled with
`ASAN_OPTIONS=detect_leaks=0` and
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`; LeakSanitizer cannot run
under this workspace's ptrace supervision. The GitHub workflow retains its
normal leak check and independently rebuilds Debug/Release and the Vita VPK.

Guest inputs remain independent: the compiled freestanding homebrew ELF has
SHA256 `6791aa24adefe05fe84174e93719410fbf07dfc0c882e0e9ee21abe3c6716ffa`.
The PS2DEV2.0.0 archive is verified against SHA256
`c8e5dedccf62084d476894e88cd0451b57f1ed288e741eb3c1263010aaffc028`;
both SDK sample source hashes are checked before its unchanged build. No EE
PC, guest opcode, SDK source or SDK packet byte is replaced by fixture setup.
Each profile's provenance records its exact ELF file hash; embedded debug
paths can differ while the execution reports remain identical.

## Required SDK evidence

- Raw SetupThread still stops at00100eec after11349 instructions. Original
  BAL/NOP and copied-kernel-work checks remain, including hash fb32452b.
- With no IOP peer, the SDK observes a real zero CMDINIT state for50000
  instructions. SIF1 has no pending/submitted/completed batch.
- Seven decoded IOP fixture instructions post SMCOM/CMDINIT through the
  original shared mailbox. The earlier CACHE checkpoint remains exact.
- At50121 EE instructions, the original syscall119 is next at00108e64,
  with an empty queue. At50122, it has executed: next PC00108e68, v0=1,
  one actual pending batch, zero completions and zero native exceptions.
- The genuine SDK descriptor is source00124f80, destination00018000,
  logical size20, rounded32 bytes, attributes44 and wire hash b3c480ba.
- Execution continues to sceSifInitRpc+b0 (00105fd0, opcode8c430010),
  accessing unsupported RAM alias20123f10 after50155 instructions.
  This is an address boundary, not an RPC success or a reached main.
- Only after recording that pending state, the explicit consumer copies
  the real32 queued bytes into IOP RAM. Twelve more decoded IOP instructions
  load all eight words (19 cumulative IOP instructions, zero exceptions).
  The five logical SIFCMD words are
  `00000014 00000000 80000002 00000000 20125200`; the three actual padding
  words `00000000 00000001 00000000` are verified as well. The independent
  qualifier matches the original pktbuf symbol and recomputes the byte hash.
- The completed receipt has handle1,32 bytes and one INT_O request. Pending
  becomes zero, completions becomes one. This metadata does not invent a
  native IRQ. Every other EE/graphics/CP0/trace report field remains unchanged.

## Scope

The transport is bounded to8 batches,16 descriptors and16384 rounded bytes
per batch. It owns snapshots, rejects invalid whole batches atomically and
returns zero under real queue backpressure. The29 groups test these limits,
padding, ordering/overlap, aliases, source/table reuse, ownership, reset/reload,
real submit/stat syscalls, native failure/override guards, protected DMAC
callbacks and timed/step/budget equivalence. A decoded IOP load/store roundtrip
also returns delivered data through the real shared SIF registers.

The explicit consumer is a laboratory seam. Native DMA6/DMA10/FIFO execution,
D_CTRL timing/gates, interrupt routing, a SIFCMD server and RPC replies remain
future work. The normal Vita ELF launcher stays raw. CI cross-builds and
validates an intermediate VPK; no VPK publication or manual Vita test is
selected at this stage. The next observed boundary is the RAM alias above.

Contract: [SIF_DMA_SUBMISSION](../docs/SIF_DMA_SUBMISSION.md).
