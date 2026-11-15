# Changelog

## 0.100.0 development — native instruction-clock Random/Wired and TLBWR

- Add native Random reads, six-bit Wired writes with reset/bounds and
  deterministic countdown over the eligible replacement range.
- Execute canonical guest TLBWR without changing Index or staging words;
  share indexed descriptor normalization with a separate random-write counter.
- Advance only at native counted-instruction boundaries, including data faults
  and terminal instructions; exclude failed fetches, IRQ-only entry and observers.
  Give Wired reset priority and keep the flat/HLE execution loop separate.
- Add 27 groups covering all Wired bounds, protected entries, real data/code
  refill handlers and ERET retry, SPR, delay/annul slots and budget/timer equality.
- Require tlb_random and at least 119 tests in future publication gates.
- Retain the accepted 0.97 device diagnostic; intermediate publication stays
  disabled. This is not EE pipeline/cycle accuracy or BIOS/game support.

## 0.99.0 development — native TLBR preserves scratchpad read/modify/write

- Fix native TLBR to preserve EntryLo0.S and clear reserved EntryLo1 bit 31.
  Guest permission updates followed by TLBWI now retain the scratchpad target.
- Keep the historical descriptor/SDK HLE readback masks as a separate profile.
- Add regression evidence: old native code fails 9 of 16 groups; fixed code
  passes all 16, including real guest TLBP/TLBR/TLBWI and fault/ERET retry.
- Cover all 48 slots, seven normal page sizes, Global reconstruction, reserved
  bits, GPR sign extension, invalid indices, delay/annul slots and run budgets.
- Verify native readback/writeback on a copy of the real SDK SPR descriptor.
- Require native_tlb in full CI and future publication gates; retain the
  accepted 0.97 device lab and disable intermediate VPK publication.

## 0.98.0 development — native EE scratchpad data mapping

- Accept the 0.97.0 Vita photograph and exact device log; preserve CI receipt.
- Add native SPR tag decoding (aligned virtual EntryHi), fixed 16 KiB offsets, ASID/Global
  qualification and V/D faults. Keep physical addresses distinct from SPR targets.
- Reject undefined SPR layouts, overlapping mappings and unqualified SPR fetch.
- Retain the older descriptor/probe inspection contracts and SDK flat profile.
- Require scratchpad CPU regression tests, including guest TLBWI, Modified repair
  and ERET retry, all memory families and exact window boundaries.
- Disable candidate VPK publication for this intermediate development version.

## 0.97.0 milestone — native EE MMU instruction execution on Vita

- Add explicit CPU MMU execution, separate from host/DMA/HLE flat APIs.
  Route supported fetch/scalar/COP1/merge/quadword accesses through segment
  privileges, direct kernel segments, ASID/page resolution and physical bus.
- Deliver TLB load/store refill, invalid and modified faults, address errors
  and physical bus errors with EPC/BD, BadVAddr, Context and EntryHi state;
  select BEV/common/refill vectors and preserve nested EPC/BD.
- Add native Context transfers and COP0 availability checks. Keep illegal,
  duplicate, SPR and missing-bank states visibly Unsupported; reject HLE use.
- Add a shared original encoded guest lab: real TLBWI, two data pages,
  translated function call and four guest-handled faults/ERET, 113 instructions.
  Start it on Vita, retain SDK/ELF controls, add R+RIGHT replay and versioned log.
- Require native test evidence to agree across Debug/Release before ordinary
  Git VPK publication. Retain complete independent SDK/VRAM/display proof.


## 0.96.0 development — read-only EE TLB page resolver

- Add ordinary mapped-page resolution for Read/Write/Fetch, seven legal page
  sizes, even/odd PFN selection, current ASID/Global and exact page offsets.
- Classify miss, invalid, modified, duplicate and unsupported outcomes without
  producing a usable address on failure or changing any bank/CPU state.
- Share tag decoding with TLBP while preserving its earlier first-slot lab
  convention; reject duplicate mappings, illegal masks and SPR explicitly.
- Add independent division/range oracles and 3024 original-SDK table queries;
  require both new suites in CI, alongside all previous regressions.
- Keep CPU/DMA/HLE bus dispatch and architectural exception entry separate.
  Retain publish=false and the accepted 0.94.0 device build; no new Vita test.


## 0.95.0 development — EE TLB tag probe

- Accept the supplied physical 0.94.0 log/photo: real KExit(0), both timer
  wakes, all 48 descriptor writes and matching second-message framebuffer.
- Add canonical TLBP to the explicit bank: stored per-entry page masks,
  low-byte ASID, both Global bits, deterministic Index miss and probe count.
  Preserve descriptor words, raw staging fields and the flat memory bus.
- Add standalone instruction/field coverage and 720 original-SDK bank queries
  against an independent range oracle; require both suites in automatic CI.
- Keep Random/TLBWR, translation, refill and pipeline/privilege modeling out
  of this descriptor step. Retain publish=false; no new Vita test requested.


## 0.94.0 milestone — complete SDK lifecycle on Vita

- Enable the explicit idle-event, descriptor and root process-exit policies
  in the bundled Vita SDK demo. Run bounded 2048-attempt chunks, retain SELECT
  cancellation and increase the total cap to 4,000,000 attempts.
- Show the original second-message framebuffer after genuine KExit(0), with
  completion diagnostics and a versioned log. Preserve the earlier ELF controls.
- Add 16 lifecycle checks for device chunks, cancellation/reload, teardown/replay,
  every scaled pixel, padded pitch and terminal stability: 111 CTests per profile.
- Independently qualify all 4 MiB and the final viewport from original SDK
  font bytes. Require Debug/Release agreement before ordinary-Git VPK publication.
- Keep earlier explicit SDK profiles intact. This is an empty-ROM/HLE SDK lab,
  without BIOS/game support or real-time pacing of guest sleep durations.

## 0.93.0 development — original SDK root process exit

- Add an opt-in, nonreturning root KExit(4) policy and distinct Stop::Exited.
  Preserve the exact 32-bit exit status, original syscall PC and count.
  Do not raise a synthetic syscall exception, return value or diagnostic BREAK.
- Retire owned EE thread contexts, semaphores and callbacks while preserving
  RAM, framebuffer and peripheral evidence. Keep CPU/session terminal across
  further runs; require a new load for another process. Native BIOS/OSDSYS
  shutdown and device/DMA cancellation are not implemented by this policy.
- Complete the unchanged original SDK at KExit(0), 2614043 instructions,
  after both sleeps, second text and all 48 guest TLB descriptor writes.
- Add 21 process-exit groups and 25 SDK checks, including rejected contexts,
  nonzero statuses, callback precedence, resource retirement, partition
  equality and reload. Run 110 CTests per host profile and preserve all 192
  earlier canonical SDK reports. Full final VRAM remains a0a1acbc.
- Retain prior default/idle/descriptor blockers, the proven Vita presentation
  and publish=false. No physical test requested for this development stage.

## 0.92.0 development — original SDK indexed TLB descriptors

- Add an explicit CPU-wide descriptor storage bank with raw Index, EntryLo0/1,
  PageMask, Wired and EntryHi transfers. Execute counted TLBR/TLBWI with
  48 slots, six-bit selection, cache-mode normalization and TLBR read masks.
- Keep the bus flat; Random/TLBWR, TLBP, address translation and refill are
  still unsupported. Default CPU, SDK idle profile and Vita stay unchanged.
- Execute the original SDK-installed syscall 86 handler, rather than adding
  a host SetTLBEntry shortcut. All 48 original table entries match a separate
  oracle decoded from the unchanged ELF. InitTLB returns after 2614039
  instructions; the real KExit(0) syscall 4 blocks at 2614043.
- Add 19 descriptor groups and 24 SDK checks, including partition equality,
  rejection, reload, reset and attachment ownership. Run 108 CTests/profile;
  preserve all 187 earlier canonical SDK reports and both existing frames.
- Retain publish=false and request no device test for this host development
  stage. No process exit success is fabricated at the new blocker.

## 0.91.0 development — optional owned timer events during idle

- Record the accepted physical 0.90.0 log and photograph verdict: SDK LAB
  and DISPLAY PASS, real text/cursor, matching b91cc705 framebuffer hash.
- Predict the next unlatched enabled timer edge with divider phase, sticky
  flags, compare/wrap/ZRET behavior and tied-source reporting.
- Opt in explicitly to blocked timer progress; retain CP0, thread, epoch
  and owned single-source callback guards. Dispatch through the existing
  INTC path, wake only on guest signals, and repark non-waking callbacks.
- Run the original SDK through both sleeps and the second message. Verify
  all 4 MiB VRAM independently against the original MSX font and layout.
  Stop naturally at unsupported MTC0 Wired in InitTLB (0010768c).
- Add 23 clock groups and 15 SDK session checks; run 106 CTests in Release
  and Debug ASan/UBSan. Compare instruction/time/state partitions and all
  earlier canonical SDK reports. Clock accounting remains a virtual lab.
- Keep the proven instruction-only Vita session and milestone publication
  disabled for this development version. No new physical test requested.

## 0.90.0 milestone — original SDK framebuffer on Vita

- Add a production queue-driven SDK session shared by host and Vita. Execute
  the existing empty-ROM IOP peer and SIF callbacks without SDK PC/count gates.
- Decode a bounded single DISPFB/DISPLAY view and render through a portable,
  checked nearest RGB presenter. Preserve viewport padding and GS state.
- Start the bundled original Hello World automatically on Vita; add R+LEFT
  replay and keep LEFT/raw SQUARE paths. Log SDK/VRAM/display verdicts for the
  physical test. The genuine nanosleep wait remains parked.
- Build the original pinned SDK sample in CI, verify its loadable-image
  fingerprint and source, require same-directory byte reproducibility, and
  package exact ELF/source/license bytes. Include real SDK checks in VPK proof.
- Pass 104/104 Release and Debug ASan/UBSan tests, 8 presenter groups and
  19 session checks. Cross-check the actual display against the independently
  constructed 0.89.0 frame and compare the full Vita viewport across profiles.
- Enable normal Git milestone publication of the VPK and validation artifacts.
  Physical Vita test accepted on 2026-11-14; see builds/validation-0.90.0.md.

## 0.89.0 development — shared IMAGE uploads and original SDK text

- Add explicit SharedUpload32, retaining old Lab64/Shared32 behavior. Support
  bounded forward CT32/24 host-to-local transfers with latched BP/BW/PSM,
  packed RGB24 partial pixels, retained alpha, final padding and physical wrap.
- Reject unsupported source fields, formats, directions, crossing extents and
  active reconfiguration. Preserve upload prefixes on cancel/soft reset and
  deep-stage cursor/memory/counters for whole-DMA rollback.
- Unchanged SDK builds and uploads Hello, World! through its real instructions,
  returns from scr_printf at 134950 instructions, then parks in nanosleep's
  WaitSema at 135384. No fake wakeup or display event is injected.
- Independently verify every pixel in 94 source blocks against the pinned MSX
  font and compare all 4 MiB of VRAM with the original spacing/clear/cursor
  policy. Export a verified 640x224 framebuffer capture as a CI artifact.
- Pass 102/102 Release and Debug ASan/UBSan tests, including 17 new upload
  groups. Preserve all 150 earlier reports; all 182 canonical reports and both
  binary captures agree between profiles.
- Keep scanout, idle timer progress and Vita presentation for later work;
  milestone publication remains disabled and no device test is requested.

## 0.88.0 development — shared 4 MiB framebuffer/depth memory

- Add opt-in Shared32 storage for PSMCT32/24 and PSMZ32. Pack GS page/block/
  column addresses, BP/BW units, final Z XOR and 4 MiB wrap. Share physical
  words between color and depth; keep Lab64 and all old profiles unchanged.
- Render selected untextured primitives through FRAME/ZBUF views with a
  2048-coordinate domain and scissor. Support variable framebuffer stride,
  bases, FBMSK and PSMCT24 high-byte retention. Retain DTHE=0; reject texture
  and transfer operations until they have coherent shared-memory semantics.
- Deep-stage VRAM in GIF DMA, reject allocation failure, and move successful
  transactions into place. Late invalid data rolls back memory and state.
- Unchanged SDK commits its 15-qword setup DMA, clears 640x224 color/Z samples,
  and returns naturally from init_scr at 64256 instructions. Next stop is the
  first font-upload BITBLTBUF at scr_putchar+0x54 / 64758 instructions.
- Add 17 mandatory VRAM groups; pass 101/101 Release/Debug ASan/UBSan checks.
  Preserve all 123 old canonical reports; all 150 reports match host profiles.
- Keep scanout, shared texture uploads and milestone publication outside this
  intermediate stage. No manual Vita test is requested.

## 0.87.0 development — selected display-register bank

- Add explicit KernelDisplay selection, inheriting CRT/IMR. Retain raw PMODE,
  DISPFB1/2, DISPLAY1/2 and BGCOLOR values with scalar alias/width rules,
  CSR read mirrors and privileged reset. Preserve earlier address maps.
- Keep display observations separate from CRT validity and rendering state;
  reset, reload and rejected operations retain the documented lifetime rules.
- Add 13 mandatory display test groups and unchanged-SDK checkpoints. Original
  display stores now reach GIF DMA at 00101058 / 64247 instructions.
  Compare all 240 setup-packet bytes with the original linked ELF and identify
  FRAME_1 FBW=10 as the first decoder rejection. Verify atomic DMA rollback.
- Pass 100/100 Release and Debug ASan/UBSan tests. Preserve all 98 earlier
  canonical reports; all 123 reports agree between host profiles.
- No scanout/shared GS VRAM or SDK image is claimed. Keep milestone publication
  disabled; no manual Vita test is needed for this intermediate step.

## 0.86.0 development — settled TV PCRTC configuration

- Add explicit KernelCrt selection, inheriting the IMR ABI. SetGsCrt ID 2
  configures SMODE1/2, SRFSH, SYNCH1/2 and SYNCV atomically for NTSC/PAL,
  interlace and FIELD/FRAME. Sample OSD videoOutput for RGB/component GCONT.
- Use published PS2 Linux TV parameters and settled sync-start state.
  Preserve the void return ABI, root/exception/callback guards and guest
  override precedence. Other modes retain native syscall stops.
- Expose selected timing-register scalar MMIO and CSR read mirrors;
  preserve upper halves on 32-bit writes, invalidate mode after direct writes,
  reject merge/quadword and unselected lanes before effects.
- Add mandatory CRT tests and original SDK wrapper verification. Unchanged
  Hello World returns from SetGsCrt and stops at the genuine PMODE store,
  PC 00101004 / 64226 instructions. Existing profiles retain their old reports.
- Keep timing clocks, DVE, display circuits and candidate publication outside
  this intermediate step. No manual Vita test is requested.


## 0.85.0 development — retained IMR kernel ABI

- Add the explicit KernelImr selection with GsGetIMR/GsPutIMR and negative
  interrupt variants. Put returns the replaced mask; get observes the same
  normalized bank as MMIO writes. Preserve the independent upper V0 lane.
- Require a process root and selected device. Ordinary calls reject in IRQ
  callbacks; interrupt variants execute there. Retain guest syscall override
  precedence, delay-slot/EXL/ERL traps and all earlier execution profiles.
- Add mandatory gs_imr_syscalls tests covering mask exchanges, all 16-bit
  inputs, IRQ callbacks, register preservation, real SDK wrapper encodings,
  reset/reload isolation and split-budget equivalence.
- Verify all four wrapper objects and their instructions from pinned SDK
  libkernel.a. Observe unmodified Hello World's pre-call, completed syscall,
  JR return and final SetGsCrt stop at PC 00105834 / 64219 instructions.
- Keep candidate publication disabled; no manual Vita test is requested.


## 0.84.0 development — GS CSR/IMR initialization

- Add an explicit untimed CSR/IMR bank with aligned 32/64-bit base-register
  accesses and KSEG aliases. CSR commands self-clear; IMR retains bits 8..12
  and forces bits 13/14. IMR MMIO reads mirror CSR, following PCSX2.
- Separate full lab reset from GS soft reset. Discard parser/render state
  while preserving color/depth/texture words and cumulative observations.
  CSR reset does not reset DMA, RAM or kernel state.
- Preserve raw profiles. The unchanged pinned SDK executes CSR RESET in its
  JAL delay slot and stops at native GsPutIMR syscall 113, PC 001058d4 after
  64211 instructions. No syscall result, video mode or IRQ is fabricated.
- Require gs_control in automatic checks. Add an SDK selection with all
  pre-reset checkpoints compared to FileIO, plus symbol/disassembly-backed
  assertions at the new blocker. Keep milestone publication disabled.


## 0.83.0 development — 2026-11-13 (no VPK candidate)

- Promote the original decoded IOP peer into the core with explicit Command,
  AbsentBind and EmptyRomFileIo modes. Preserve legacy test wrappers and
  program behavior; expose guarded install/resume/reply observation APIs.
- Add a single-client empty rom0: endpoint for readonly OPEN, invalid-fd
  small READ and CLOSE. No descriptors/data are fabricated: results are
  ENOENT, pinned FileIO's zero-byte read behavior, and EBADF respectively.
- Validate command/packet/client/result pointers, ABI sizes, namespace/mode,
  terminators and disjoint DMA destinations before reply/state writes.
  Emit actual IOP CNT/END chains, including48-byte read metadata.
- Require25 new endpoint/ABI/pointer/loop/budget/negative groups. The unchanged
  SDK binds, issues all three FileIO calls, receives data and RPC END through
  SIF0, executes its own callbacks and returns from GetRomName.
- Pin the next stop: original SD at00100fe0, in GsPutIMR's branch delay slot,
  targets GS CSR12001000 after64209 instructions. Five callbacks returned,
  four waiters were woken, all608 SIF1 payload bytes completed; no pixels.
- Require39 canonical SDK reports in Release and Debug, retaining all27
  earlier reports. Empty namespace only; no ROM data, host filesystem, native
  IRX/IOP OS or automatic DMA9/10 scheduling. Vita publication stays disabled.

## 0.82.0 development — 2026-11-13 (no VPK candidate)

- Permit an owned single-source GIF/SIF0 DMAC completion to enter the HLE
  callback while all threads wait. Check live masks/Status, process ownership,
  exception epoch, callback validity and capsule state before any effects.
- Keep parked thread frames intact. Guest interrupt semaphore signaling
  makes a waiter ready; callback return selects that saved frame. A callback
  without a wake reparks, never executing a waiting continuation.
- Teach run/step and qualification about the selected idle event boundary.
  No event/zero budget consumes no instructions, timer ticks or trace entries;
  native vector and terminal-stop behavior retain their contracts.
- Require34 new idle/packet/budget/guard/fault groups. Extend the original
  decoded IOP laboratory fixture with a bounded absent-server RPC END that
  echoes genuine BIND pointers and returns NULL server/buffers.
- The unchanged SDK executes iSignalSema at00105894, wakes root1 from
  semaphore19, frees its packet, executes all8388616 nopdelay instructions,
  retries FileIO BIND with handle4 and rpc_id3, and waits on semaphore20.
- Require27 execution reports across both host profiles. All20 previous
  reports remain byte-identical; add seven delivery/wake/return/delay/retry
  checkpoints. No IOP FileIO service, native IOP OS or device test candidate.

## 0.81.0 development — 2026-11-13 (no VPK candidate)

- Add five exact word reset slots to the selected shared DMAC profile:
  GIF's unused0x1000a080 slot plus D_PCR/D_SQWC/D_RBSR/D_RBOR. Only zero
  configuration is accepted; reads return the selected reset value zero.
  Count accepted writes and report the bounded profile separately.
- Extend selected D_STAT low-half W1C acknowledgements to all16 positions,
  retaining mask commands only for GIF/SIF0. Invalid high masks reject the
  entire write before any acknowledgement. Legacy GIF-only behavior stays.
- Require20 new decoded-program/alias/lane/merge/reset/ownership/negative
  groups. Keep MMIO out of RAM merge operations and SDK RAM aliases.
- The unchanged SDK executes its former failing SW, completes all five
  reset-slot stores, preserves SIF0 mask/armed state and calls GetRomName.
  It sends a genuine64-byte FileIO RPC BIND to server0x80000001, then blocks
  in WaitSema after60519 instructions with no native exception or graphics.
- Require20 SDK execution reports in both host profiles, including the
  original reset trace, ROM-query branch/delay slot and pending bind bytes.
  Native IOP FileIO and manual Vita candidate publication remain pending.

## 0.80.0 development — 2026-11-13 (no VPK candidate)

- Add explicit KernelEntry bootstrap selection and host --qualify-kernel.
  Install selected Status=0x00030c01 and DMAE=1 before the first instruction;
  subsequent guest DI/EI and DMA control remain authoritative. Preserve raw
  and diagnostic bootstrap defaults and transactional load/reload behavior.
- Require17 new profile/decoded-peer/packet-guard groups. An original IOP
  laboratory program validates both actual SIF1 INIT_CMD packets, learns the
  EE receive buffer and constructs SET_SREG(0,1) in IOP RAM.
- Deliver those bytes through the existing bounded SIF0 seam. The unchanged
  SDK handler executes SW at0x00107af8, rearms SIF0, and returns the complete
  EE context. SDK then sets RPCINIT and executes main->init_scr.
- Pin the next stop: SW zero to unmodeled0x1000a080 at0x00100f68 after60242
  instructions. Archive request/reply/interrupt/store/return checkpoints and
  original disassembly in both host CI profiles. No visual output yet.
- Keep native IOP OS/DMA9/10 scheduling and Vita candidate publication out of
  this laboratory increment; normal Vita ELF loading retains the raw profile.

## 0.79.0 development — 2026-11-13 (no VPK candidate)

- Add bounded coherent32-MiB UNCACHED_SEG/UCAB_SEG EE RAM views. Share
  canonical addresses with ELF metadata/overlap and HLE argument/stack/code
  guards; retain physical hardware DMA fields and separate IOP translation.
- Require24 new alias groups and strengthen existing ROM/INTC/GIF/DMA cases
  to verify RAM behavior without accidentally invoking devices.
- The unchanged SDK executes its former uncached LW boundary, initializes
  all32 RPC table entries, sends the real opt=1 RPC request and waits on
  sreg0 with RPCINIT zero. Both real request packets are loaded by IOP code.
- Another1000 EE instructions still wait after request delivery: no fake
  RPC reply, native exception or main. Preserve all earlier checkpoints.
- Keep manual Vita candidate publication disabled; CI validates its VPK.

## 0.78.0 development — 2026-11-13 (no VPK candidate)

- Implement119/118 and exact interrupt forms for a bounded SIF DMA submission
  queue. Own real rounded source bytes, return positive handles, retain
  pending status until an explicit consumer copies every byte into IOP RAM.
- Require29 sender/receiver/ABI/lifetime/guard groups and exact SDK checkpoints
  before/after submission and delivery. Decoded IOP instructions verify all
  eight words of the unmodified SDK INIT_CMD packet, including padding.
- Original PS2SDK now reaches an unsupported RAM alias at sceSifInitRpc+b0
  after50155 instructions. No RPC reply, native DMA6/DMA10 engine or main.
- Keep queue, consumer, IRQ and timing limits explicit; publication disabled.

## 0.77.0 development — 2026-11-13 (no VPK candidate)

- Decode EE data-cache hit DHWBIN/DHIN/DHWOIN in the existing coherent memory
  profile; preserve data and avoid MMIO transactions. Other CACHE modes stop.
- Require 13 cache groups covering register lanes, operands, delay slots,
  guest-modified code, GIF DMA visibility and timed/untimed budget equivalence.
- Preserve the unchanged SDK CACHE checkpoint, then require its actual later
  stop at sceSifSetDma (119), PC 00108e64, after 50122 instructions.
  SIF DMA, IOP runtime and main remain unimplemented/unreached.
- Upload both peer qualification reports and include CACHE evidence in CI
  provenance. Keep manual Vita candidate publication disabled.

## 0.68.0 development — 2026-11-12 (no VPK candidate)

- Add separate SetSyscall ID300 registration and selected INTC12 HLE entry,
  single interrupt capsule, I_STAT acknowledgement and immutable return gate.
  Restore all register lanes and the exact interrupted PC/delay-slot pair.
- Support IRQ suspension of an existing syscall and bounded nested calls;
  guard return-depth ownership, unknown/mixed sources and new exceptions.
- Add36 interrupt groups and4 black-box gate checks. Require intc12_dispatch
  in automated checks; the complete suite now contains81 CTest cases.
- The unchanged pinned SDK completes INTC12 setup and reaches AddIntcHandler2
  for INTC11 after19276 instructions; main remains unreached. Keep independent
  guest work-RAM reconstruction and raw11349-instruction baseline.
- No physical Vita candidate or retest requested at this intermediate stage.


## 0.67.0 development — 2026-11-12 (no VPK candidate)

- Add selected256-slot SetSyscall installation/override/removal and real
  guest handler execution with four bounded context capsules. Preserve128-bit
  registers, COP1/HI/LO/SA/CP0 context and scalar return values.
- Add an immutable one-instruction HLE return gate and side-effect-free
  instruction observation across RAM/ROM/gate sources. No guest instruction
  patch or host substitute for SDK kCopy is used.
- Add35 dispatch groups and4 black-box gate checks (26 qualification checks);
  all80 CTest cases pass locally in Debug ASan/UBSan and Release.
- Unmodified SDK startup completes six table updates and seven guest calls,
  copies/executes its own kernel work blocks, and stops at special INTC12
  registration300 after14797 instructions. Verify work RAM against an
  independent reconstruction from original ELF symbols and blob bytes.
- Keep publication disabled; no physical Vita retest requested.

## 0.66.0 development — 2026-11-12 (no VPK candidate)

- Add an opt-in four-counter EE register bank with 16-bit COUNT/TARGET,
  selected MODE/W1C semantics, BUSCLK dividers, target/overflow events,
  zero return and live INTC IRQ routing. Unsupported modes/accesses reject.
- Add a deterministic instruction-clock CPU path and timer/INTC state in
  qualification JSON; preserve the raw fast run loop without attachment.
  This remains a timing lab rather than a cycle-accurate PS2 scheduler.
- Add43 timer groups, including a scalar oracle, guest IRQ/ERET handler,
  bounds, clock phase, masks, BD/EPC and execution-budget equivalence.
  Add4 black-box checks (22 total); the suite configures79 CTest cases.
- The unchanged official SDK executable now passes T3_MODE and stops at
  SetSyscall116 in InitAlarm after11395 instructions, before main.
  Keep candidate publication disabled; no physical Vita retest requested.

## 0.65.0 development — 2026-11-12 (no VPK candidate)

- Add explicit single-root bootstrap HLE: validated stack/context, SDK
  argc/argv, finite/default heap boundaries and six selected kernel services.
  Preserve ordinary syscall exceptions outside the supported contract.
- Retain validated ELF range metadata transactionally and isolate process
  lifetime from rejected loads, CPU reset and raw/Vector execution.
- Add35 bootstrap test groups and4 qualification checks; require the
  unchanged official SDK executable in both raw and HLE profiles. It now
  handles SetupThread, SetupHeap and FlushCache and reaches a T3_MODE
  read after11382 instructions; main is still blocked.
- Keep physical candidate publication disabled; no Vita retest requested.

## 0.64.0 development — 2026-11-12 (no VPK candidate)

- Add bounded external ELF qualification with exact128-bit GPR/CP0 state,
  a32-entry pre-step trace and explicit runtime-stop outcomes. No syscall
  interception or compatibility success is inferred.
- Validate selected EE ELF ISA/ABI/machine profiles,table and segment bounds,
  permissions,file-backed entry,size and file-read errors transactionally.
  Preserve legacy R5900 EABI and official PS2DEV v2.0.0 R5900 ABI2 files.
- Add14 black-box report checks and15 ELF profile groups;both host profiles
  pass77 CTest cases. Automate the unchanged standard SDK Hello World build
  and its current SetupThread60 blocker. Preserve source/archive provenance.
- Accept targeted physical0.63.0 compiled-ELF results. Keep candidate
  publication disabled until a substantial new execution path is ready.

## 0.63.0 — 2026-11-12

- Add a reusable external graphics ELF session with isolated GIF/GS and DMA,
  transactional file loading, caller attachment restoration and image export.
  Vita SQUARE and host --graphics-elf share this path.
- Compile original freestanding C/assembly with pinned Zig0.13.0/Clang into
  a real little-endian MIPS-II O32 ELF. Guest code builds all GIF packets in
  RAM, submits26 normal DMA transfers and updates three complete tile frames.
  Startup/LEFT loads that ELF from app0, without host-side packet setup.
- Add18 file/session integration groups including all24 intermediate row
  checkpoints, budgets, cancellation, malformed reloads and unsupported code.
- Automate every configured check in Debug ASan/UBSan and Release, require
  compiled guest coverage, retain machine-readable reports and verify guest
  reproducibility. Publish actual VPK through Git only for milestone candidates.
- Accept physical0.62.0:1420/1420 self-tests PASS,17 bundled ELFs PASS,FRAME24
  hashes/work match and photo agrees. Full device tests become optional;
  milestone checks focus on the changed user-facing path.

## 0.62.0 — 2026-11-12

- Add bounded PSMCT24 FRAME rendering: preserve destination high bytes,
  combine FBMSK, use destination-alpha factor128, and reject DATE draws
  according to PCSX2’s PS2-tested profile. Keep source ATST/PABE and
  independent color/depth routing. Other framebuffer formats remain unsupported.
- Add24 test groups (GIF762),an original nested EE/DMA scene with independent
  full-surface verification,and host smoke/self-test/PPM commands. Vita LEFT
  displays upper PSMCT32 and lower PSMCT24 tiles plus a cyan point.
- Record the incoming physical0.61.0 result:1396/1396 self-tests PASS,
  COPY24 hashes and work counts match;median4.131 guest MIPS.
- Build and verify the actual0.62.0 VPK in Actions after host/Vita checks;
  publish the binary,checksum,preview and CI logs through Git into builds.

## 0.61.0 — 2026-11-12

- Add matching SPSM/DPSM=PSMCT24 local copies within the fixed BP128/BW1
  slot. Transfer source RGB while preserving every destination high byte,
  including safe directed overlap. Keep full bounds preflight,direction
  normalization and unsafe-traversal rejection. Mixed32/24 formats remain
  strict. No new arrays,state fields or counters; raw32 copies stay exact.
- Preserve IMAGE/carry,pending UV,CPU/GS reset and whole DMA staging rules.
  TEX0/TEXA do not select the transfer format. Independent frozen-source
  references retain destination alpha rather than copying source alpha.
- LEFT seeds quadrant alpha32/64/128/192,uploads packed RGB24,then makes
  three tile copies and two overlapping RGB shifts. Upper nearest32-bit
  view precedes overlap; lower bilinear24-bit view uses TA0=128 afterward.
  Guest:18 instructions,7 DMA tags/364 qwords,11 GIF tags/50 values,
  7 vertices,4 primitives,6561 color/Z writes,2464 samples/blends,
  5 copies/2560 texels. IMAGE304/1280/2. Hashes e11870a0/2cc96ba1/1c22baf5.
- 25 new groups:GIF738/738,CTest71/71 ASan/UBSan. All4096 format pairs,
  source/destination alpha bytes,4160 horizontal+4160 vertical cases,
  2D overlap/flags,bounds,retry,mixed copy chains,partial IMAGE24,pending
  geometry,all geometry/filters/both views,reset,normal/nested rollback,
  budgets and verifier damage. Previous RGB24 IMAGE scene remains exact.
- Incoming physical0.60.0:all1371 groups,17 ELF and boot/IOP/SIF probes
  pass; photo,hashes and zero RGB carry agree. EE median241954 us
  (4.133 guest MIPS),-58 us/-0.024% versus0.59.0,no material speed change.
  Physical0.61.0 pending;VPK APP_VER06.10,same Title ID. No game boot.


## 0.60.0 — 2026-11-12

- Add fixed-slot BITBLTBUF DPSM=PSMCT24 host-to-local IMAGE uploads.
  Consume continuous little-endian RGB triples across row/qword/tag
  boundaries; preserve each destination high byte. Carry up to two bytes
  until a complete texel. Validate byte-based header bounds before effects;
  ignore final padding. Cancel clears only carry, retaining committed RGB.
  Keep the32-bit upload path,raw32 local copies and selected bounds strict.
- Include RGB carry in normal/nested DMA staging and CPU/GS reset behavior.
  TEX0/TEXA cannot reinterpret transfer bytes. Two small cursor fields,
  no new arrays or counters. Uploaded-texel counts include complete words.
- LEFT shows gray panels before RGB24 upload and colored panels afterward.
  Original nested guest:18 instructions,7 DMA tags/192 qwords,7 GIF tags/
  74 values,15 vertices,8 primitives,6017 color/Z writes,1920 samples/blends.
  IMAGE112 payloads/512 texels/2 uploads. Hashes811d17ed/40b429a1/0f8a4665.
- 26 new groups:GIF713/713,CTest70/70 ASan/UBSan. All channel/destination
  alpha bytes,widths1..64,full4096-texel surface,tail alignments,carry phases,
  endian/row crossings,every IMAGE chunk1..64,atomic header/busy rejection,
  cancel/restart,pending UV,views/copies,reset,normal/nested rollback,
  budgets and negative verifier. Previous TEXA scene remains exact.
- Incoming physical0.59.0:all1345 groups,17 ELF and boot/IOP/SIF probes
  pass; photo and hashes agree. EE median242012 us (4.132 guest MIPS),
  -60 us/-0.025% versus0.58.0,no material speed change in this series.
  Physical0.60.0 pending;VPK APP_VER06.00,same Title ID. No game boot.


## 0.59.0 — 2026-11-12

- Add selected TEX0 PSMCT24 reads sharing the existing32-bit texture
  words. Ignore stored high bytes; TEXA TA0 supplies alpha, AEM makes
  black RGB transparent. Expand addressed neighbors before filtering,
  then retain the established TFX/fog/fragment pipeline. PSMCT32 ignores
  TEXA; TA1 is retained but unused without PSMCT16. Raw uploads/copies
  remain PSMCT32. No new storage arrays or counters.
- LEFT compares PSMCT32 and PSMCT24 TA0=64/128. Top nearest without AEM;
  bottom bilinear with AEM for24-bit views. Guest:18 instructions,
  7 DMA tags/138 qwords,5 GIF tags/70 values,15 vertices,8 primitives,
  6017 color/Z writes,1920 samples/blends. Original raw tile and independent
  scene reference; hashes351c5d0f/40b429a1/991b3165.
- 26 new groups:GIF687/687,CTest69/69 ASan/UBSan. Exhaust all TA0 bytes,
  stored alpha bytes,AEM and single RGB bits,all256 bilinear weight pairs,
  TFX/TCC,addressing,ATST,PABE/FBA,DATE/Z,pending UV,all geometry/filters,
  live IMAGE,raw copies,reset,normal/nested DMA rollback,budgets and
  negative verifier probes. Previous directed-copy scene remains exact.
- Incoming physical0.58.0:all1319 groups,17 ELF and boot/IOP/SIF probes
  pass; photo and hashes agree. EE median242072 us (4.131 guest MIPS),
  -299 us/-0.123% versus0.57.0,no material conclusion from one series.
  Physical0.59.0 pending;VPK APP_VER05.90,same Title ID. No game boot.


## 0.58.0 — 2026-11-12

- Add TRXPOS DIRX/DIRY traversal to the fixed PSMCT32 local-copy slot.
  Normalize overlapping reverse axes as in the inspected PCSX2 Move
  setup; reject unsafe traversals before any effect. Accepted copies
  equal an immutable source snapshot without a temporary core surface.
  Keep strict uploads, bounds, counters, pending geometry and DMA rollback.
- LEFT draws nearest tiles before right/down overlap copies and a
  bilinear sprite afterward. Guest:18 instructions,7 DMA tags/111 qwords,
  5 GIF tags/43 values,7 vertices,4 primitives,6561 color/Z writes,
  2464 samples,5 copies/2560 texels. Hashes:2dbeb4c9/2cc96ba1/68d3c485.
- 24 new groups:GIF661/661,CTest68/68 ASan/UBSan. Independent snapshot
  references cover4160 horizontal and4160 vertical cases plus2D matrices,
  all flags, normalization, bounds, atomic rejection/retry, IMAGE, pending
  UV, geometry/filters, reset, normal/nested DMA rollback and budgets.
  The previous scene remains exact. GS buffered page hazards are excluded.
- Incoming physical0.57.0:all1295 groups,17 ELF and boot/IOP/SIF probes
  pass; photo and hashes agree. EE median242371 us (4.126 guest MIPS),
  +347 us/+0.143% versus0.56.0; no material conclusion from one series.
  Physical0.58.0 pending;VPK APP_VER05.80,same Title ID. No game boot.


## 0.57.0 — 2026-11-12

- Add selected synchronous TRXDIR=2 local copies within the isolated
  PSMCT32 texture slot: fixed BP128/BW1 source and destination, six-bit
  source/destination coordinates, bounded1..64 rectangle dimensions.
  Validate both spans before effects; accept disjoint/exact-self copies,
  reject partial overlap/direction flags. No temporary copy surface.
- Keep color/Z arrays, IMAGE counters and pending geometry independent.
  Add copy/texel counters retained by CPU reset and cleared by GS reset.
  Busy IMAGE rejects copy reconfiguration/trigger; whole DMA staging
  rolls back copied data/counters. Upload retains zero source fields.
- LEFT builds four tiles through three chained16x16 copies, then compares
  nearest/bilinear sprites. Guest:18 instructions,7 DMA tags/105 quadwords,
  5 GIF tags/37 values,7 vertices,4 primitives,6561 color/Z writes,
  2464 samples,3 copies/768 texels. Surfaces:a56484e5/2cc96ba1/db44f1c5.
- 24 new groups:GIF637/637,CTest67/67 ASan/UBSan. Fields/axes/bounds,
  disjoint/self/overlap/chain cases,size independence,separate arrays/
  counters,IMAGE/pending UV,geometry/filter equivalence,reset,REGLIST,
  normal/nested DMA rollback/retry,budgets,negative verifier and prior scene.
- Incoming physical0.56.0:all1271 groups,17 ELF and boot/IOP/SIF probes
  pass. Photo and hashes agree. EE median242024 us (4.132 guest MIPS),
  -1 us versus0.55.0,no material speed change. Physical0.57.0 pending;
  VPK APP_VER05.70,same Title ID. Still no shared GS VRAM or game boot.

## 0.56.0 — 2026-11-12

- Add A+D PRMODECONT/PRMODE with write-source semantics: reset AC=1;
  AC=0 PRIM changes only kind and active PRMODE replaces attributes.
  AC changes retain effective state; inactive PRMODE writes are ignored,
  not cached as a latent bank. Keep strict selected fields and all prior
  PRIM wire paths. PRMODE/AC retain pending vertices; CPU reset retains
  state, GS reset restores AC=1. No new storage arrays or vertex fields.
- LEFT compares identical PRIM/PRMODE textured fog columns, then a
  PRMODE alpha-blended sprite and IIP/fog triangles. Original nested
  guest:18 instructions,7 DMA tags/149 quadwords,5 GIF tags/81 values,
  28 vertices,12 primitives,6018 color/Z writes,320 blends,1280 samples.
  Independent surfaces:bec96865/962d6998/bef5cd25.
- 24 new groups:GIF613/613,CTest66/66 ASan/UBSan. All selected attributes,
  inactive writes/no latent mux,AC transitions,all PRIM wires,geometry/
  texture/fog/blend equivalence,pending IIP,reset,filter/SCANMSK/alpha/
  IMAGE,REGLIST,normal/nested DMA rollback/retry,budgets and verifier.
  Existing full-register oracles include the documented AC=1 reset;
  previous surfaces and work counters remain exact.
- Incoming physical0.55.0:all1247 groups,17 ELF and boot/IOP/SIF probes
  pass. Photo and hashes agree. EE median242025 us (4.132 guest MIPS),
  -222 us/-0.092% versus0.54.0,no material speed change.
  Physical0.56.0 pending;VPK APP_VER05.60,same Title ID.

## 0.55.0 — 2026-11-12

- Add selected A+D SCANMSK modes0/2/3 for all/even-suppressed/odd-suppressed
  target rows. Apply parity after XYOFFSET and before fragment sampling,
  fog/tests/blend and color/Z writes. Preserve vertex/primitive assembly,
  pending attributes and IMAGE uploads. Mode1/high bits stay unsupported.
  CPU reset retains mask; GS reset clears it. No new storage/counters.
- LEFT compares three textured/fog columns with all/odd/even rows and
  masked/surviving points. Original nested DMA guest:18 instructions,
  seven DMA tags/136 quadwords,five GIF tags/68 values,29 vertices,
  13 primitives,5378 color/Z writes,1280 texture samples. Full independent
  surfaces:610d85c5/1bbcbc58/bef5cd25.
- 21 new groups:GIF589/589,CTest65/65 ASan/UBSan. Every row and reserved
  field, geometry/IIP/fog/filter matrices,offset/scissor,pending mask
  changes,AFAIL/DATE/Z/blend/FRAME,reset/live IMAGE,REGLIST and normal/
  nested DMA rollback/retry,step/budgets,negative verifier and prior scene.
- Incoming physical0.54.0:all1226 groups,17 ELF and boot/IOP/SIF probes
  pass. Photo and scene hashes agree. EE median242247 us (4.128 guest
  MIPS),+10 us/+0.004% versus0.53.0,no material speed change.
  Physical0.55.0 execution pending;VPK APP_VER05.50,same Title ID.

## 0.54.0 — 2026-11-12

- Add A+D/PACKED/REGLIST XYZF2 and XYZF3. Decode XY, unsigned 24-bit Z
  and eight-bit F before the existing vertex path. Both variants update
  shared coordinate/FOG latches; XYZF3 and PACKED ADC suppress only drawing.
  Existing XYZ2/3 retains full-width Z and current F. Strict padding and
  integer XY rules remain, with atomic REGLIST and whole DMA transactions.
- LEFT sends fog panels through A+D XYZF, continues a pending triangle via
  PACKED XYZF and finishes with mixed REGLIST XYZF Z24 max/XYZ2 Z32 max
  points. 18 instructions, 7 DMA tags/112 quadwords, 5 GIF tags/45 values,
  18 vertices, 9 primitives, 6402 color/Z writes, 2304 texture samples.
  Independent surfaces: a7413485/73776e98/bef5cd25.
- 23 new groups: GIF568/568, CTest64/64 ASan/UBSan. All F bytes/Z boundary
  and wire combinations, all PACKED padding bits, coordinate/fractional
  rules, primitive/texture/filter matrices, suppressed continuation,
  mixed legacy attributes, REGLIST/reset/scissor/alpha/Z, normal/nested
  DMA rollback/retry, budgets, corrupted verifier and previous fog scene.
- Incoming physical0.53.0: all1203 groups, 17 ELF and boot/IOP/SIF probes
  pass. Photo and scene hashes agree. EE median242237 us (4.128 guest
  MIPS), -127 us/-0.052% versus0.52.0, no material speed change.
  Physical0.54.0 execution pending; VPK APP_VER05.40, same Title ID.

## 0.53.0 — 2026-11-12

- Add selected GS fog: PRIM.FGE, A+D/REGLIST/PACKED FOG and A+D FOGCOL.
  Cache vertex F through triangle/line assembly, winding and suppressed
  strip/fan kicks. Points use current F; flat sprites use completing F;
  lines/triangles floor their independent affine F. Post-TFX RGB uses
  denominator 256 and retains alpha before existing fragment stages.
- LEFT draws four textured fog levels and a two-triangle fog gradient.
  Original nested DMA guest: 18 instructions, 7 DMA tags/121 quadwords,
  5 GIF tags/53 values, 17 vertices, 8 primitives, 6401 color/Z writes,
  2304 samples. Full surfaces: aecf76a5/53a26aa1/bef5cd25.
- 24 new groups: GIF545/545, CTest63/63 ASan/UBSan. Wire/padding and
  primitive matrices, 65536 independent RGB samples, TFX/TCC, AFAIL,
  blend/DATE, pending/reset state, ADC continuation, REGLIST and whole
  nested DMA transactions, step/budgets, damaged verifiers and prior scene.
  Update previous unsupported-flag tests now that FGE is supported.
- Incoming physical 0.52.0: all1179 groups, 17 ELF, boot/IOP/SIF and
  size scene PASS. Photo and all scene hashes agree. Median242364 us
  (4.126 guest MIPS), +25 us/+0.010% versus 0.51.0; no material change.
  Physical 0.53.0 execution pending; VPK metadata05.30, Title ID retained.

## 0.52.0 — 2026-11-11

- Accept TEX0 TW/TH independently in 0..6: 49 logical sizes, including
  1x1 and rectangles. Repeat masks and clamp limits follow each axis for
  nearest and independently addressed bilinear neighbors. Existing region
  bounds remain in slot space. Keep fixed TBP/TBW/PSM and 64-word upload
  stride; dimensions do not clear/reallocate texture or change the cursor.
- LEFT compares four sizes (1x1,2x4,4x2,16x8): nearest repeat above,
  bilinear clamp below. Original guest:18 instructions,seven DMA tags/150
  quadwords,five GIF tags/82 values,19 vertices,10 primitives,6017 color/Z
  writes,no blends;64 IMAGE payloads,256 texels,one upload,1920 samples.
  Independent complete color/Z/texture:5fb4d89d/2b15e9a1/bef5cd25.
- 29 new groups:GIF521/521,CTest62/62 ASan/UBSan. All49 size pairs,
  address/filter/TFX/TCC matrices,every14-bit UV per axis over all sizes
  with repeat/clamp and both filters (917504 samples),1x1 edge cases,
  region bounds,all geometry kinds,pending UV/state/reset/live IMAGE,
  alpha/blend,strict rejection,transactions,budgets and damaged verifiers.
  Prior64x64 scenes retain exact targets/counters; no added GS storage.
- Incoming physical0.51.0 passes GIF492,EE370,IOP168,SIF64,DMA56,
  all ELF/boot/smoke probes and three hashes. EE median242339 us
  (4.126 guest MIPS),+150 us/+0.062%:no material speed change.
  Physical0.52.0 execution pending.


## 0.51.0 — 2026-11-11

- Add selected FST/TME points, line lists and line strips. Points sample
  current raw UV; lines interpolate unsigned 10.4 UV before existing
  address/filter/TFX/fragment stages. Optional line IIP and point/line ABE.
  Retain original half-open integer DDA coverage, flat/IIP color and Z.
  Strip continuation carries UV after ADC, zero-length and off-target
  segments. Reuse existing latches; no new GS storage or texture formats.
- LEFT draws nearest/bilinear point grids, six affine lines and a blended
  bilinear IIP strip, plus cyan point. Original guest: 18 instructions,
  seven DMA tags/414 quadwords; eight GIF tags/343 values,151 vertices,
  143 primitives,4489 color/Z writes,120 blends;64 IMAGE payloads,256
  texels,one upload,392 samples,pending=0. Full independent targets:
  color 1296f8a9, depth eba5e761, texture bef5cd25.
- 32 new groups: GIF 492/492, CTest 61/61 ASan/UBSan. Flag/wire matrix,
  sixteen directions, exhaustive endpoint fractions on both axes,
  TFX/TCC/filter/IIP, strip/list equivalence and skipped/degenerate/clipped
  continuation, state/reset, alpha/depth/blend, live IMAGE, transactions,
  budgets and damaged verifiers. Earlier triangle/sprite scenes unchanged.
- Incoming physical 0.50.0 passes GIF 460, EE 370, IOP 168, SIF 64,
  DMA 56, all ELF/boot/smoke probes and three hashes. EE median242189 us
  (4.129 guest MIPS), +231 us/+0.095%: no material speed change.
  Physical 0.51.0 subsequently passed; see validation-0.52.0.md.


## 0.50.0 — 2026-11-11

- Add selected affine FST/TME triangle lists, strips and fans with
  optional IIP/ABE. Cache raw UV at both pending vertices, pair it with
  XY/RGBA/Z through winding normalization, and carry it through strip/fan
  continuation including ADC/degenerate completions. Interpolate 10.4 UV
  with exact nonnegative barycentric weights before existing texture
  addressing/filtering/TFX/alpha/depth/blend/masks. STQ remains unsupported.
- LEFT draws four textured quads using two triangles, IIP MODULATE with
  bilinear, a mirrored strip and a blended fan, plus a cyan point. Original
  guest: 18 instructions, seven DMA tags/157 quadwords, five GIF tags/89
  values, 64 IMAGE payloads/256 texels/one upload, 1920 samples, 25 vertices,
  12 primitives, 6017 color/Z writes, 480 blends. Independent complete
  frame/Z/texture oracles: f9839720/841c6821/bef5cd25.
- Add 31 groups: GIF 460/460, CTest 60/60 ASan/UBSan. All PRIM wires/flags,
  six vertex orders, flat/IIP × TFX/TCC/filter matrix, Q independence,
  shared-edge coverage, strip/fan equivalence, ADC/degenerate continuation,
  clipping/full UV/address modes, alpha/depth/masks, reset, transactions,
  budgets and damaged verifiers. Prior sprite/filter scenes remain exact.
  Two additional 32-bit UV latches; no new texture surfaces or VRAM model.
- Incoming physical 0.49.0 log/photo pass GIF 429, EE 370, IOP 168, SIF 64,
  DMA 56, all ELF/boot/smoke probes and three hashes. Median EE 241958 us
  (4.133 guest MIPS), -334 us/about -0.138% elapsed: no material speed change.
  Physical 0.50.0 subsequently passed; see validation-0.51.0.md.

## 0.49.0 — 2026-11-11

- Add selected TEX1_1=0x60 (equal base-level min/mag linear) alongside
  nearest=0. Preserve 10.4 interpolation, subtract half a texel, address
  four neighbors independently and floor horizontal before vertical
  interpolation with four-bit weights for all RGBA channels. Handle
  negative/upper neighbors through existing repeat/region/clamp modes.
  Filtered RGBA enters the prior TFX/alpha/depth/blend/mask path.
- LEFT compares nearest above and bilinear below for four quarter-texel
  phases, plus a cyan point. 18 instructions, seven DMA tags/147 quadwords,
  four GIF tags/80 values, 64 IMAGE payloads/256 texels/one upload,
  1920 logical samples, 6017 color/Z writes, no blends. Independent full
  color/Z/texture oracles: 5dad651d/b64de9a1/bef5cd25.
- Add 27 groups: GIF 429/429, CTest 59/59 with ASan/UBSan. Exhaust every
  65536 byte pair and all 16 weights on each axis (2097152 samples),
  asymmetric 2D weights, staged-rounding literals, negative/upper edges
  in all address modes, clipping/reversal/state/reset, TFX/alpha/Z,
  live uploads, transactions/budgets and damaged verifiers. All prior
  nearest scenes, exact targets/counts and original fixtures remain.
- Incoming physical 0.48.0 log/photo pass GIF 402, EE 370, IOP 168,
  SIF 64, DMA 56, all ELF/boot/smoke probes and three hashes. EE median
  242292 us (4.127 guest MIPS), -33 us: no material speed change.
  Physical 0.49.0 execution remains pending.

## 0.48.0 — 2026-11-11

- Accept complete unsigned 10.4 UV through A+D/PACKED/REGLIST. Cache
  raw endpoint bits and perform pixel-center interpolation before the
  final /16 nearest floor. Keep reserved/padding fields strict, integer
  XY, existing address/TFX/alpha/depth/blend pipeline and transactions.
- LEFT draws four quarter-texel phases, forward UV above/reversed below,
  plus a cyan point. Original guest: 18 instructions, seven DMA tags/139
  quadwords, four GIF tags/72 values, 64 IMAGE payloads/256 texels/one
  upload, 1920 samples, 6017 color/Z writes, zero blends. Independent
  complete-surface oracles: color 94ecc515, depth b64de9a1, texture bef5cd25.
- Add 26 groups: GIF 402/402, CTest 58/58 with ASan/UBSan. Full 14-bit
  wire/constant-nearest corpora, all 16x16 endpoint phases over scales
  and reversals, boundary literals, clipping/regions, strict controls,
  source alpha/TFX/depth, prefix/reset, transactions/budgets and negative
  verifiers. Update earlier fraction-rejection fixtures to reserved bits.
  All previous integer-UV scenes, packages and tests are retained.
- Incoming physical 0.47.0 log/photo pass all 376 GIF groups, other
  CPU/IOP/SIF/DMA groups, all ELF/boot/smoke probes and three hashes.
  EE median 242325 us (4.127 guest MIPS), +46 us: no material change.
  Physical 0.48.0 testing remains pending; bilinear/STQ not added.

## 0.47.0 — 2026-11-11

- Add independent U/V REPEAT, CLAMP, REGION_CLAMP and REGION_REPEAT
  through CLAMP_1. Fixed 64x64 repeat uses six low coordinate bits;
  region clamp saturates to an ordered interval; region repeat uses
  (coordinate AND mask) OR fix. Active region fields must stay within
  0..63; ignored repeat/clamp fields retain all ten bits. Reserved
  bits and invalid active regions reject before state changes.
- LEFT uploads an original 64x32 pattern and draws four U-mode columns
  with V CLAMP above and V REGION_REPEAT below, plus a cyan point.
  18 instructions, seven DMA tags/602 quadwords, 11 GIF tags/80 values,
  512 IMAGE payloads/2048 texels/one upload, 1920 samples, 6017 color/Z
  writes, no blends. Independent complete-surface oracles: color
  01a6b925, depth b64de9a1, texture 4599b0c5.
- Add 27 groups: GIF 376/376, CTest 57/57 with ASan/UBSan. Exhaust
  every UV 0..1023 for all 16 modes, every 64x64 mask/fix pair and
  2080 ordered intervals per axis; test strict fields, clipping/state,
  alpha/TFX, upload visibility, transactions, budgets and damaged oracles.
  Existing probes, VPKs and the Vita SCE linker gap are retained.
- Incoming physical 0.46.0 log/photo pass all 349 GIF groups, remaining
  CPU/IOP/SIF/DMA groups, all ELF/boot/smoke probes and three hashes.
  EE median 242279 us (4.127 guest MIPS), +8 us: no material change.
  Physical 0.47.0 testing remains pending.

## 0.46.0 — 2026-11-11

- Add MODULATE(0), HIGHLIGHT(2), HIGHLIGHT2(3) alongside DECAL(1) in
  fixed-slot TEX0_1. RGB products floor at /128; highlights add vertex
  alpha; texture arithmetic saturates independently of COLCLAMP. TCC=0
  uses vertex alpha; TCC=1 selects saturated product, texture alpha,
  saturated sum or texture alpha respectively. Shaded RGBA enters the
  existing alpha/depth/PABE/blend/FBA/FRAME stages.
- LEFT draws four TFX columns with texture alpha on top and vertex alpha
  below, all blended over a dark background, plus a cyan point. Original
  nested guest: 18 instructions, seven DMA tags/99 quadwords, four GIF
  tags/80 values, 16 IMAGE payloads/64 texels, 1920 samples/blends, 6017
  color/Z writes. Every word of all three surfaces is checked independently;
  color 524679cd, depth 3f0e46a1, texture cbb763c5.
- Add 24 GIF groups (349 total), including all 65536 component pairs for
  all four modes/both TCC values, literal vectors, source/mask/order tests,
  transactional retry, budgets and negative oracles. CTest: 56/56 ASan/UBSan.
  Retain previous probes and packages; no game boot/shared VRAM expansion.
- Reserve a page between read-only and writable Vita ELF segments so
  vita-elf-create has room for SCE metadata after growth of the test binary.
  Verify original and converted LOAD ranges plus SELF/VPK generation.
- Incoming 0.45.0 physical log/photo pass EE 370, IOP 168, SIF 64, GIF 325,
  DMA 56, all ELF/boot/smoke checks. Color/depth/texture match host. Median
  EE 242271 us (4.128 guest MIPS), +0.112% elapsed: no material speed change.
  Physical 0.46.0 execution remains pending.

## 0.45.0 — 2026-11-11

- Add bounded host→local PSMCT32 GIF IMAGE uploads into a separate 64x64
  texture slot: BITBLTBUF fixed DBP=128/DBW=1, forward TRXPOS, bounded
  TRXREG and TRXDIR start/cancel. Four little-endian RGBA texels per
  quadword, final padding ignored, cursor retained across IMAGE packets.
  Busy reconfiguration and oversized headers reject before effects.
- Add integer UV through A+D/PACKED/REGLIST and selected PRIM TME/FST
  sprites with optional ABE. Fixed TEX0 64x64/nearest/DECAL, selectable TCC
  alpha, CLAMP edges. Pixel-center UV uses the unclipped/reversible rectangle;
  sampled RGBA feeds existing alpha/depth/blend/mask stages. Add texture
  upload/sample/checksum diagnostics to existing GS/DMA transactions.
- LEFT uploads an original 16x16 gradient/checker and a corner texel, then
  draws two scaled overlapping sprites and a clamp strip: 18 instructions,
  seven DMA tags/117 quadwords, peak=2/final empty stack. GIF six tags,
  47 register values, 65 IMAGE payload quadwords, 257 texels/two uploads,
  2848 samples, 6945 color/depth writes, 1120 blends. Independent color,
  depth and texture oracles: 081c382d/d4e5dba1/8e71bc68.
- Add 36 GIF groups (325 total), strict fields, UV wire/padding, upload
  pitch/bounds/padding/splits/full surface, busy/cancel/retry, nearest
  scaling/reversals/clamp, TCC/alpha/PABE/FBA/depth, clipping/cache/reset,
  REGLIST/DMA rollback, SQ slots, complete arrays, budgets and negative
  verifiers. Older UV-descriptor rejection fixtures now use unsupported
  descriptors. All 55 CTest cases pass with ASan/UBSan; prior probes retained.
- VPK 04.50, title HNKVITA02, log test-0.45.0.log. Physical Vita execution
  pending. No shared/swizzled VRAM, textured triangles/STQ, palettes,
  mipmapping/bilinear, full GS raster accuracy or PS2 game boot added.

Device feedback for 0.44.0: EE 370/370, IOP 168/168, SIF 64/64,
GIF 289/289, DMA 56/56 and all ELF/boot/smoke checks pass. Photo agrees
with depth scene; color dc670102/depth 3a9d5d6d, 7901 color and 8333 Z
writes. Median 242001 us (4.132 MIPS), range 241914–242229 us
(4.128–4.134), about +0.0244% elapsed time from 0.43.0. No material speed
change is demonstrated. User attachments are summarized only.


## 0.44.0 — 2026-11-11

- Add a separate 64x64 PSMZ32 depth target, full-width raw/PACKED XYZ2/XYZ3
  Z transport, TEST ZTE/ZTST NEVER/ALWAYS/GEQUAL/GREATER and selected
  ZBUF_1 ZBP=2/ZMSK. Compare unsigned reverse Z; ZTE off disables depth
  writes, while ZMSK masks writes without bypassing the test. Reset depth
  to zero with writes masked. No shared/swizzled VRAM layout is claimed.
- Interpolate depth independently of IIP color with exact bounded unsigned
  integer weights; sprites use their completing vertex Z. Cache Z through
  strip/fan/line continuation and ADC/XYZ3. Alpha AFAIL independently gates
  color/depth; ZB_ONLY now writes depth, FB_ONLY/RGB_ONLY do not. DATE and
  failed Z suppress both. Add depth_writes/depth_checksum diagnostics and
  include the target/caches in existing whole-request DMA staging.
- LEFT runs an original intersecting-depth-triangle/invisible-ZB_ONLY
  occluder/line probe: 18 instructions, seven DMA tags/47 quadwords,
  peak=2/final empty stack; two GIF tags/46 values, 17 vertices/eight
  primitives, 7901 color writes/8333 depth writes, color dc670102/depth
  3a9d5d6d. Independent coordinate/plane formulas check all 8192 words.
- Add 34 GIF groups (289 total), all 524288 TEST values, every Z bit/wire,
  65536 low-byte depth pairs per ZTST, uint32 boundaries, masks/alpha
  interactions, interpolation/assembly, lifecycle, REGLIST/DMA retry, SQ
  slots, full-frame/nested rollback, budgets and negative verifiers.
  Adapt older zero-Z rejection cases to still-invalid XY/padding/reserved
  fields. All 54 CTest cases pass with ASan/UBSan; prior probes retained.
- VPK 04.40, title HNKVITA02, log test-0.44.0.log. Physical Vita execution
  pending. No textures, shared VRAM/scanout, full PS2 raster accuracy or
  game boot added. Previous version branches/packages remain.

Device feedback for 0.43.0: EE 370/370, IOP 168/168, SIF 64/64,
GIF 255/255, DMA 56/56 and all ELF/boot/smoke checks pass. Photo agrees
with DATE/PABE/FBA scene; 57 quadwords/7905 writes/531 blends, 8125f1e7.
Median 241942 us (4.133 MIPS), range 241840–242238 us (4.128–4.135).
Elapsed median differs from 0.42.0 by about -0.034%; no material speed
change is demonstrated. User attachments are summarized only.


## 0.43.0 — 2026-11-11

- Add TEST_1 DATE/DATM for the fixed PSMCT32 target: compare previous
  destination alpha MSB with DATM; rejection suppresses color regardless of
  AFAIL. Depth/reserved fields and context 2 remain unsupported.
- Add one-bit PABE and FBA_1 registers. PABE gates ABE using shaded source
  alpha >=128. FBA forces output alpha bit seven after tests/blending and
  before FRAME mask; RGB_ONLY still preserves destination alpha. State
  changes retain cached vertices and existing transaction/reset semantics.
- LEFT runs an original destination-alpha mask/PABE ramp/FBA line probe:
  18 instructions, seven DMA tags/57 quadwords, peak=2/final empty stack;
  two GIF tags/56 values, 19 vertices/nine primitives, 7905 color writes,
  531 blends, all 4096 RGBA words checked independently, hash 8125f1e7.
- Add 29 GIF groups (255 total), all 65536 TEST fields, all alpha bytes,
  DATE/AFAIL interactions, 127/128 PABE boundary, FBA ordering, masks,
  shading/assembly/cache/reset, invalid writes, REGLIST/DMA retry, SQ slots,
  full frame, nested rollback, budgets and negative verifiers. Adapt prior
  DATE rejection checks to still-unsupported ZTE. 53 host CTest cases pass.
- VPK 04.30, title HNKVITA02, log test-0.43.0.log. Physical Vita execution
  pending. Prior releases/branches/probes remain. No textures, depth,
  hardware-accurate VRAM/scanout or game boot added.

Device feedback for 0.42.0: EE 370/370, IOP 168/168, SIF 64/64,
GIF 226/226, DMA 56/56 and all ELF/boot/smoke checks pass. Photo agrees
with four AFAIL bands and cyan marker. Guest matches 95 quadwords,
6017 writes/768 blends, f94484e8. Benchmark median 242025 us (4.132
MIPS), range 241961–242145 us (4.130–4.133), just +2 us from 0.41.0:
no material speed change demonstrated. Attachments are summarized only.


## 0.42.0 — 2026-11-11

- Add TEST_1 ATE/ATST/AREF/AFAIL for all supported primitives. Test shaded
  source alpha before blending/FRAME mask. Implement all eight comparisons;
  KEEP/ZB_ONLY suppress color, FB_ONLY writes RGBA, RGB_ONLY preserves
  destination alpha while blending RGB. No depth storage is added.
- Retain TEST fields with ATE off, preserve pending vertices/colors on state
  writes, and include the new state in existing REGLIST/DMA transactions.
  DATE/DATM/depth/reserved bits stay strict. Reset TEST to zero.
- LEFT runs an original four-band AFAIL/alpha-feedback frame via nested DMA:
  18 instructions, seven DMA tags/95 quadwords, peak=2/final empty stack;
  GIF three tags/93 values, 35 vertices/14 primitives, 6017 pixel writes,
  768 blends, independent full-frame oracle and checksum f94484e8.
- Add 26 GIF groups (226 total), all 65536 alpha/reference pairs per ATST,
  all 16384 valid fields, failure modes, masks/blending/IIP, assembly/cache,
  lifecycle, invalid writes, REGLIST/DMA retry, SQ slots, nested rollback,
  budgets and negative verifiers. 52/52 CTest cases pass with ASan/UBSan.
- VPK 04.20, title HNKVITA02, log test-0.42.0.log. VitaSDK release build
  succeeds without warnings. Physical Vita execution is pending. Prior
  VPKs/branches/probes remain; no game/BIOS boot, textures or depth added.

Device feedback for 0.41.0: EE 370/370, IOP 168/168, SIF 64/64,
GIF 200/200, DMA 56/56; all 17 EE ELFs, IOP ELF, boot and smoke checks pass.
Alpha-blend guest matches: 28 quadwords, 6885 writes, 1892 blends, 713f7b59.
Photo agrees with the scene. Median EE 4.132 MIPS (242023 us), range
4.126–4.134 (241907–242353 us). Elapsed median differs from 0.40.0 by
about -0.014%; this series shows no material speed change. Attachments
were inspected and summarized, not copied into source or the VPK.


## 0.41.0 — 2026-11-11

- Add selected PRIM ABE RGB blending for every supported primitive, ALPHA_1
  source/destination/zero selectors and source/destination-alpha/FIX factor,
  plus COLCLAMP clamp/wrap control. Use defined signed floor division by 128,
  then D, then clamp or modulo-256 RGB. Preserve shaded source alpha and
  apply FRAME mask last. Reset lab defaults: ALPHA=44, COLCLAMP=1, ABE off.
- Add blended_pixels diagnostic work count after clipping and before mask.
  Skipped/out-of-scissor primitives do no blend work. ALPHA/COLCLAMP writes
  preserve pending position/RGBA; parser and whole-request DMA transactions
  include blend controls/counter. Other attributes and selector 3 stay strict.
- LEFT sends 28 quadwords through the existing nested guest: 18 instructions,
  seven DMAtags, peak=2/final empty stack. Two overlapping sprites, a shaded
  translucent triangle, alpha-ramp line and cyan point. GIF five tags,
  33 values (10 AD/23 RL), 12 vertices/six primitives/6885 pixel writes,
  1892 blends; all 4096 words match independent layer formulas, 713f7b59.
- Add 24 GIF groups (200 total), one CTest case (51 total), blend smoke/PPM/PNG.
  Cover 81 equations, exact-dyadic floor oracle, all 65536 half-average byte
  pairs, all 256 factors, signed floors/limits, output alpha, IIP alpha,
  masks/clipping/skips, primitive identities, state lifecycle, failed writes,
  REGLIST/DMA rollback/retry, SQ slots, full frame, step/budgets/negatives.
  Adapt four prior ABE rejection groups to still-unsupported attributes.
- VPK 04.10, title HNKVITA02, log test-0.41.0.log. Physical Vita testing
  pending. No PABE/FBA, textures/depth, full GS VRAM/scanout, new DMA timing,
  JIT or game boot support added. Prior releases and graphics probes retained.

Device feedback for 0.40.0: EE 370/370, IOP 168/168, SIF 64/64,
GIF 176/176, DMA 56/56; all 17 EE ELFs, IOP ELF, boot and smoke checks pass.
Line guest matches host: 34 quadwords, skip=1, 4361 writes, hash 334d53b5.
Photo confirms frame, colored X, zigzag and cyan point. EE median 4.131 MIPS
(242057 us), range 4.129–4.133 (241937–242184 us), about +0.12% from 0.39.0
by elapsed median. No material speed change is shown by this series.


## 0.40.0 — 2026-11-11

- Add flat/IIP line lists and strips, PRIM=1/2/9/10. Lists consume pairs;
  strips retain the newest endpoint/RGBA. ADC/XYZ3 suppress the current
  completion while advancing assembly. Zero-length lines assemble without
  pixels and still update retained color. PRIM/PRE/reset/retry remain strict.
- Use an original integer lab raster rule: max-axis steps, nearest integer
  minor displacement with half ties away from start, start included/end
  excluded. Floor RGBA interpolation uses the original step parameter.
  XYOFFSET/SCISSOR/FRAME mask apply; at most 8190 iterations/64 writes per
  line under the selected coordinate bounds. No GS hardware accuracy claim.
- LEFT: original nested guest sends 34 quadwords via seven DMAtags in 18
  instructions, peak=2/final empty stack. Gradient frame, two flat crossing
  lines, zigzag with one skipped bridge and cyan point; eight GIF tags,
  37 values (13 AD/1 direct PACKED/23 RL), 18 vertices/13 primitives,
  skip=1/4361 pixel writes. All 4096 words match independent coordinate
  formulas, hash 334d53b5. Add line smoke/PPM and native PNG.
- Add 24 GIF groups (176 total), one CTest case (50 total). Cover wire paths,
  pair/strip assembly, endpoints, 1089 octant vectors with independent
  half-cell inequalities, tie vectors, degeneracy, all RGBA byte lanes,
  gradient directions, clipping/masks/bounds, skip paths, lifecycle, failed
  REGLIST/DMA retry, guest SQ slots, 64-loop strip, nested rollback,
  step/budgets and verifier negatives. Adapt three prior rejection groups
  to still-unsupported PRIM/flags; all older graphics probes retained.
- VPK 04.00, title HNKVITA02, log test-0.40.0.log. Physical Vita testing
  confirmed above. No texturing, depth/blending, GS subpixel/VRAM/scanout, new DMA
  timing/IRQ, JIT or game boot support added.

Device feedback for 0.39.0: EE 370/370, IOP 168/168, SIF 64/64,
GIF 152/152, DMA 56/56; all 17 EE ELFs, IOP ELF, boot and smoke checks pass.
ADC/XYZ3 guest matches host: skip=4, 39 quadwords/6089 pixel writes,
hash fde0f58d. Photo confirms both separate gradient panels and cyan point.
EE median 4.126 MIPS (242358 us), range 4.123–4.129 (242170–242535 us),
about -0.10% from 0.38.0 by elapsed median; no material speed change shown.


## 0.39.0 — 2026-11-11

- Accept packed XYZ2 ADC (bit 111) and XYZ3 (descriptor/register 0x0d)
  through PACKED, A+D and REGLIST. Suppression applies only to the current
  completed primitive; coordinates/colors are still consumed and retained.
  Points, sprites and flat/IIP triangle lists/strips/fans share the kick path.
- Keep a canonical XYZ coordinate latch at register 5 and a cumulative
  skipped_primitives diagnostic counter. Prefix skips are not sticky; skipped
  completion advances lists/edges/rims. Suppressed primitives visit no pixels.
  Keep zero-Z/integer-XY/reserved-field restrictions and transaction rules.
- LEFT runs an original 39-quadword nested-DMA guest. One strip draws two
  separate gradient panels with two bridge triangles skipped; A+D/REGLIST
  XYZ3 also suppress two gap points. 18 instructions, seven DMAtags, peak=2,
  empty final stack; GIF eight tags/32 values (12 AD, 16 direct PACKED, 4 RL),
  13 vertices/10 assembled primitives/four skips/6089 writes, hash fde0f58d.
  Every framebuffer pixel matches independent direct channel formulas.
- Add 24 GIF groups (152 total), one CTest case (49 total), ADC smoke/PPM/PNG.
  Cover all skip paths, nonsticky prefixes, flat/IIP cache advancement, raw
  RGBA, all reserved XYZ bits, canonical latch, transactions/retry, resets,
  guest SQ delay slots, nested rollback, step/budgets and negative verifier.
  Adapt prior ADC/XYZ3 rejection cases to still-unsupported reserved fields.
- VPK 03.90, title HNKVITA02, log test-0.39.0.log. Prior branches, VPKs and
  probes retained. Physical Vita testing confirmed above. No texturing, depth/blending,
  GS subpixel/VRAM/scanout, new DMA timing/IRQ, JIT or game boot added.

Device feedback for 0.38.0: EE 370/370, IOP 168/168, SIF 64/64,
GIF 128/128, DMA 56/56; all 17 EE ELFs, IOP ELF, boot and smoke checks pass.
Strip/fan counters and hash d68bc60d match host; photo confirms the two
smooth gradient rectangles and cyan point. EE median 4.130 MIPS (242118 us),
range 4.127–4.137 (241712–242330 us), about +0.04% from 0.37.0 by elapsed
median. This series shows no material speed change.


## 0.38.0 — 2026-11-11

- Add flat/IIP triangle strips and fans (PRIM=4/5/12/13). Strips retain the
  latest edge; fans retain the hub/latest rim. Position/color pairs advance
  after every triangle, including degenerate and clipped triangles. Existing
  integer coverage, color rounding, masks and strict field validation remain.
- Preserve shared vertices across GIF tags/EOP and transaction copies. Explicit
  PRIM/nonempty PRE/reset restart assembly; failed quadwords/REGLIST pairs and
  failed DMA requests retain their prior vertex caches for retry.
- LEFT runs an original 29-quadword nested-DMA strip/fan guest: 18 CPU
  instructions, seven DMAtags, peak=2/final empty stack; GIF five tags,
  37 values (10 AD/27 RL), 15 vertices/10 primitives/6089 pixel writes.
  All 4096 pixels match independent linear formulas, hash d68bc60d.
- Add 24 GIF groups (128 total) and one CTest case (48 total). Cover wire
  paths, flat provoking colors, retained RGBA, degenerate meshes, winding,
  packet/cache lifecycle, rollback/retry, clipping/masks, bounds, guest
  budgets and negative verification. Retain all older graphics probes.
- Host Debug ASan/UBSan: 48/48 CTest cases pass (leak detection disabled
  locally because this execution environment uses ptrace). Pinned VitaSDK
  builds VPK 03.80; title HNKVITA02; log test-0.38.0.log. Device test confirmed above.
  No texture/depth/blending, GS subpixel accuracy, VRAM/scanout, new DMA
  timing/IRQ, JIT or game boot support is claimed.

Device feedback for 0.37.0: 370/370 EE, 168/168 IOP, 64/64 SIF,
104/104 GIF, 56/56 DMA; all 17 EE ELFs, IOP ELF, boot and smoke checks pass.
Gouraud counters/hash match host: 23 quadwords, 12 vertices/5125 writes,
5f02d925. Photo confirms three gradient triangles and one cyan point.
EE median 4.128 MIPS (242224 us), range 4.128–4.131 (242078–242250 us),
about -0.03% by elapsed median from 0.36.0. No material speed change shown.


## 0.37.0 — 2026-11-11

- Add triangle IIP (PRIM register 0x0b), captured per-vertex RGBA and integer
  barycentric shading. Winding swaps position/color pairs; each channel uses
  exact 64-bit weighted sum and floor division at pixel centers. Q is unused;
  pixel shading does not change GS registers. Flat mode remains separate.
- Preserve coverage, masks/clipping and 4096-write bound. Pending colors obey
  PRIM/PRE/reset/retry lifecycle and REGLIST/DMA transaction policy.
- LEFT sends a new 23-quadword gradient packet through nested CALL/RET:
  18 instructions/seven DMAtags/peak=2, GIF three tags/30 values (9 AD/21 RL),
  12 vertices/five primitives/5125 pixel writes. All 4096 pixels match separate
  coordinate/color formulas, hash 5f02d925. Add Gouraud smoke/PPM and PNG.
- Add 24 GIF groups (104 total), one CTest case (47 total): wire paths,
  independent RGB/alpha formulas, permutations/colors, constant equivalence,
  Q/cache/register preservation, all lane bytes, floor, continuous edges,
  clipping/masks, lifecycle and transactions, full frame/step/budgets/negatives.
  Update the old flat rejection case because triangle IIP is now supported.
  EE=370, IOP=168, SIF=64, DMA=56 unchanged; all prior image probes retained.
- VPK 03.70, title HNKVITA02, log test-0.37.0.log. Preserve prior releases,
  images and payloads. No textures/perspective, depth/blending, strips/fans,
  full GS VRAM/scanout, new DMA timing/IRQ or game boot added.

Device feedback for 0.36.0: exact 370 EE / 168 IOP / 64 SIF / 80 GIF / 56 DMA
host matches; all 17 EE ELF/IOP ELF/boot/smoke tests pass. Flat triangle guest
matches host: 20 quadwords, 12 vertices/5125 writes, hash 9d9cc0c5. Photo
confirms triangle shapes and cyan point. EE median 4.130 MIPS (242154 us),
range 4.127–4.134 (241886–242282 us), about -0.05% from 0.35.0.
Version 0.37.0 device/photo results are recorded above.


## 0.36.0 — 2026-11-11

- Add selected flat PRIM=3 triangles through A+D/direct PACKED/REGLIST/PRE.
  Track up to two pending vertices; complete independent three-vertex lists
  with current third-vertex color. PRIM/reset and transaction rules include
  the enlarged vertex state; point/sprite behavior remains unchanged.
- Implement original signed-64-bit integer coverage at pixel centers, winding
  normalization and top/left-inclusive ties. Bound raster loops to 64x64;
  apply existing XYOFFSET/SCISSOR/FRAME mask. Degenerate triangles consume
  vertices without pixels. No hardware GS subpixel/interpolation claim.
- LEFT sends a new triangle packet through nested CALL/RET: 18 instructions,
  seven DMAtags/20 GIF quadwords, peak=2/final empty stack. GIF=3 tags,
  24 values/9 AD/15 RL, 12 vertices/five primitives/5125 pixel writes. All
  4096 pixels match independent coordinate formulas, hash 9d9cc0c5.
- Add --gif-triangle-smoke/--gif-triangle-ppm and a native host preview.
  Add 24 GIF groups (80 total), one CTest case (46 total): winding/side lengths,
  shared edges, one-pixel ties, color, degeneracy, clipping/masks, assembly,
  reset/retry, PRE/fields, REGLIST/DMA atomicity, full-frame/budgets/negatives.
  EE=370, IOP=168, SIF=64, DMA=56 unchanged; old graphics probes retained.
- VPK 03.60, title HNKVITA02, log test-0.36.0.log. Prior versions/payloads
  retained. No Gouraud/texturing/depth/blending, strips/fans, GS VRAM/scanout,
  new DMA timing/IRQ or game boot support added.

Device feedback for 0.35.0: exact 370 EE / 168 IOP / 64 SIF / 56 GIF / 56 DMA
host matches; all 17 EE ELF/IOP ELF/boot/smoke tests pass. Nested CALL/RET
matches host: 18 instructions, seven tags/16 quadwords, peak=2/final empty
stack, hash 592cff65. Photo confirms rectangle placement and cyan point.
EE median 4.132 MIPS (242042 us), range 4.123–4.137 (241744–242525 us),
about -0.04% from 0.34.0. Version 0.36.0 device/photo results are recorded above.


## 0.35.0 — 2026-11-11

- Add selected source-chain CALL/RET, ASR0/ASR1 word registers and CHCR ASP.
  CALL saves the post-inline-data return and jumps; RET transfers inline data,
  pops/clears the selected slot or terminates on an empty stack. END/REFE
  retain outstanding stack entries. Selected starts still begin with ASP=0.
- Bound nesting to two entries; overflow and late return/tag/data failures
  reject the whole current request before device effects. Preserve prior
  64-tag/1024-data bounds and synchronous transaction policy. Track maximum
  successful depth for diagnostics; reset lifecycle includes stack/history.
- LEFT runs an original 18-instruction nested guest: seven DMAtags/16 GIF
  quadwords, peak=2, final ASP=0/ASR0=ASR1=0. Other completion registers and
  every pixel match the prior reference, hash 592cff65. Add --gif-callret-smoke.
- Add 16 DMA groups (56 total), one CTest case (45 total). Cover inline returns,
  early/empty termination, stack readbacks/bus, third-call rollback/retry,
  malformed return data/destinations, tag limit, lifecycle, CPU slots, public
  step/budgets and negatives. EE=370, IOP=168, SIF=64, GIF=56 unchanged.
- VPK 03.50, title HNKVITA02, log test-0.35.0.log. Prior versions/images and
  payloads retained. No ASP resumes, REFS/MFIFO, TTE/TIE/DMAC IRQ, asynchronous
  scheduling, bus/cache timing, new raster features or game boot added.

Device feedback for 0.34.0: exact 370 EE / 168 IOP / 64 SIF / 56 GIF / 40 DMA
host matches; all 17 EE ELF/IOP ELF/boot/smoke tests pass. Four-tag chain
matches host (16 instructions, 16 quadwords, CHCR=70000005/MADR=00101540/
TADR=00101500/QWC=0/STAT=4, hash 592cff65). Photo confirms rectangle placement
and cyan point. EE median 4.133 MIPS (241943 us), range 4.124–4.134
(241923–242493 us), about +0.13% from 0.33.0. Version 0.35.0 device/photo results are recorded above.


## 0.34.0 — 2026-11-11

- Extend the synchronous GIF DMA lab with word TADR and CHCR=105 selected
  source-chain starts. Support CNT/REF/REFE/NEXT/END, inline/reference data,
  distinct TADR transitions and last-tag CHCR latch. TTE-off high tag halves
  do not enter GIF. Normal mode remains available with unchanged smoke output.
- Bound every chain to 64 DMAtags and 1024 total GIF-data quadwords. Reject
  cycles, late malformed tags/payloads, unsupported fields/IDs and source
  spans before committing any part of the current request. Chain QWC=0 tags
  are valid; preloaded nonzero QWC resumes remain outside scope.
- LEFT runs an original 16-instruction CNT/REF/NEXT/END guest: four DMAtags,
  16 GIF quadwords, CHCR=70000005, MADR=00101540, TADR=00101500, QWC=0,
  STAT=4. Every pixel matches the prior independent oracle, hash 592cff65.
- Add 16 DMA groups (40 total), --gif-chain-smoke and one CTest case (44).
  Cover transitions, high tag halves, fields, RAM ends, rollback/retry,
  tag/data bounds, mixed DMA/SQ transport, lifecycle, CPU slots, public step,
  budgets and verifier negatives. EE=370, IOP=168, SIF=64, GIF=56 unchanged.
- VPK 03.40, title HNKVITA02, log test-0.34.0.log. Preserve all prior versions,
  native images and payloads. No asynchronous DMA, CALL/RET, REFS/MFIFO,
  DMAC IRQ/TTE/TIE, bus/cache timing, new raster features or game boot added.

Device feedback for 0.33.0: exact 370 EE / 168 IOP / 64 SIF / 56 GIF / 24 DMA
host matches, all 17 EE ELF/IOP ELF/boot/smoke tests pass. Normal DMA output
matches host: 17 instructions, 16 quadwords, CHCR=1/MADR=00101100/QWC=0/
STAT=4, hash 592cff65. Photo confirms rectangle placement and cyan point.
EE median 4.128 MIPS (242250 us), range 4.126–4.132 (242003–242344 us),
about +0.31% from 0.32.0. Version 0.34.0 device/photo results are recorded above.


## 0.33.0 — 2026-11-10

- Add optional owned synchronous normal-mode GIF DMA lab, exact word
  D2_CHCR/MADR/QWC and D_CTRL/D_STAT with KSEG register aliases. Select only
  physical aligned RAM, DMAE=1, CHCR=101 and 1..1024 QWC; reject disabled,
  zero-count, other fields/modes, wide/merge and unsupported source regions.
- Stage each whole request once against current GIF state before commit.
  Late bad payloads preserve controller and image; successful starts advance
  MADR, clear QWC/STR, latch channel-2 W1C completion and accumulate counters.
  Existing direct-SQ parser/raster paths remain. No timed-loop poll is added.
- LEFT uses an original 17-instruction SW/LW guest to send the unchanged
  0.32.0 16-quadword packet and read completion. Final CHCR=1, MADR=00101100,
  QWC=0, CTRL=1, STAT=4. All pixels match the independent oracle, hash 592cff65.
- Add 24 separate DMA test groups and --gif-dma-selftest/--gif-dma-smoke.
  CTest=43; EE=370, IOP=168, SIF=64, GIF=56 unchanged. Include transactional
  late raster failure, source ends/max count, split packets, aliases/widths,
  reset, CPU merge/slot/alignment behavior, replay budgets and negatives.
- VPK 03.30, title HNKVITA02, log test-0.33.0.log. Preserve prior VPKs,
  images and guest payloads. No asynchronous DMA, chain/MFIFO, DMAC IRQ,
  bus/cache timing, new raster features, GS VRAM/scanout or game boot added.

Device feedback for 0.32.0: exact 370 EE / 168 IOP / 64 SIF / 56 GIF host
matches, all 17 EE ELF/IOP ELF/boot/smoke tests pass. REGLIST matches host:
102 instructions, 16 quadwords, 6293 pixel writes, hash 592cff65. Supplied
photo confirms yellow/blue/pink rectangle placement and cyan point. Median
EE 4.115 MIPS (243000 us), range 4.114–4.118 (242851–243073 us), about
-0.10% from 0.31.0. Version 0.33.0 device/photo results are recorded above.


## 0.32.0 — 2026-11-10

- Add selected FLG=1 REGLIST PRIM/RGBAQ/XYZ2/NOP, two raw 64-bit values per
  quadword, low before high. Cycle descriptors across NLOOP boundaries;
  discard only final odd high padding. REGLIST ignores PRE/header PRIM.
- Preflight both real values before register/vertex/raster effects; preserve
  accepted prefix and permit corrected retry. Expose format and REGLIST value
  counts. PACKED behavior and fixed integer target are retained.
- New mixed guest packet: five PACKED A+D setup writes, 15 REGLIST values,
  16 quadwords/three tags, 102 EE instructions, five primitives/6293 writes.
  Every pixel matches independent oracle, hash 592cff65. LEFT displays
  yellow/blue/pink rectangles and cyan point; original probes remain on host.
- Add --gif-reglist-smoke/--gif-reglist-ppm and 16 GIF groups for raw pairs,
  cross-loop cycling, odd padding, PRE, bounds, rejection of either half,
  raster atomicity, Q, NOP, SQ/slots, replay budgets and verifier negatives.
  GIF=56, CTest=41; EE=370, IOP=168, SIF=64 unchanged.
- VPK 03.20, title HNKVITA02, log test-0.32.0.log; prior branches, VPKs,
  native reference images and guest payloads retained. No new GS raster
  features, DMA, VRAM/scanout, timing or game-boot support is claimed.

Device feedback for 0.31.0: exact 370 EE / 168 IOP / 64 SIF / 40 GIF host
matches; all 17 EE ELFs, IOP ELF, boot and smokes pass. PACKED guest output
matches host (138 instructions, 22 quadwords, 6273 pixel writes, hash a5795375).
Supplied Vita photo confirms orange/purple/teal rectangle placement/overlap
and white point. EE median 4.119 MIPS (242758 us), range 4.116–4.124
(242470–242926 us), about -0.02% from 0.30.0. Version 0.32.0 device/photo results are recorded above.


## 0.31.0 — 2026-11-10

- Extend selected GIF PACKED descriptors to PRIM, RGBA, XYZ2, A+D and NOP,
  with saved descriptor word/index and correct NREG cycling across SQ calls.
- Validate complete headers before applying PRE PRIM 0/6. Zero-loop PRE leaves
  GS state/pending vertices untouched. Strict unsupported mode/field rejection
  and transactional quadword retry remain; prior accepted prefixes are kept.
- Decode separate RGBA/XY lanes, use packed Q=1.0 without STQ, keep direct NOP
  payload ignored, reject XYZ padding/subpixel/Z/ADC before effects. Track
  payloads, A+D subset and PRE separately; original A+D probe remains intact.
- Add a three-tag guest packet: AD setup, PRE sprite loop, direct PRIM point.
  138 EE instructions, 22 quadwords, 19 payloads/4 AD/1 PRE, five primitives,
  6273 pixel writes. All 4096 pixels match reference, hash a5795375.
- LEFT shows orange/purple/teal rectangles and white point; host adds
  --gif-packed-smoke/--gif-packed-ppm. Original red/green/blue probe retained.
- Add 16 GIF groups (40 total) covering mixed cycles, PRE ordering/zero loops,
  atomic tags, every RGBA byte, Q independence, reserved lanes, XYZ clipping,
  unsupported ADC, NOP, pause/reset, SQ/slots, budgets and negative controls.
  EE=370, IOP=168, SIF=64; CTest=40. VPK 03.10, title HNKVITA02,
  log test-0.31.0.log. Previous files, images, branches and VPKs retained.
- No new texture/depth/blending, DMA/path arbitration, full GS VRAM/scanout,
  hardware timing, ADC skip or game boot support is claimed.

Device feedback for 0.30.0: exact 370 EE / 168 IOP / 64 SIF / 24 GIF host
matches, 17 EE ELFs, IOP ELF, boot and all smokes passed. Graphics output
exactly matches host counters/hash e806e93d; supplied Vita photo confirms
red/green/blue rectangle placement and yellow point. Median EE 4.120 MIPS
(242714 us), range 4.117–4.124 (242468–242867 us), about -0.14% from 0.29.0.
Version 0.31.0 device/photo results are recorded above.

## 0.30.0 — 2026-11-10

- Add optional shared-owned GIF/GS device attached after cold CPU state.
  EE SQ forwards a complete quadword to selected 10006000/KSEG FIFO aliases,
  preserving existing align-down semantics. Reads/scalar/merge/fetch reject.
- Add bounded PACKED A+D tags, NREG 0=16, selected NLOOP<=64, EOP tracking and
  transactional quadword rejection. Accepted stream prefixes stay committed.
- Add an original fixed 64x64 software target with selected context-1 PRIM,
  RGBAQ, integer XYZ2, XYOFFSET, SCISSOR and FRAME FBMSK. Points and flat
  untextured sprites; bounded clipping loops, zero Z/tests and one frame layout.
- Guest LQ/SQ demo paints background/three rectangles/one point in 132 EE
  instructions: 21 quadwords, 20 A+D writes, five primitives, 6145 pixel writes.
  All 4096 pixels match an independent reference; frame hash e806e93d.
- LEFT verifies GIF SMOKE PASS and shows the native target at 4x scale on Vita.
  Host --gif-selftest/--gif-smoke/--gif-ppm; documented native frame preview.
- Add 24 separate GIF groups for tag/GS validation, boundaries, masks/clipping,
  rejection/prefix retry, ownership/reset, both SQ lanes/aliases/align-down,
  slots, zero/stopped work, public step/budgets 1..32 and verifier negatives.
- EE remains 370, IOP 168, SIF 64; CTest has 39 cases. VPK 03.00, title ID
  HNKVITA02, log test-0.30.0.log. All prior ELF/ROM files and versions retained.
- No textures/triangles/depth/blending, PS2 VRAM/swizzle/scanout, GS interrupts,
  GIF path arbitration/backpressure, DMA, cycle timing or game boot is added.

Device feedback for 0.29.0: exact 370 EE / 168 IOP / 64 SIF host matches;
all 17 EE ELFs, IOP ELF, boot and smokes passed. IOP ELF=10 instructions,
v0=12345679. EE median 4.126 MIPS (242382 us), range 4.123–4.131
(242094–242525 us), about -0.06% from 0.28.0. Version 0.30.0 device/photo results are recorded above.

## 0.29.0 — 2026-11-10

- Add transactional static IOP ELF32 little-endian MIPS-I/O32 load APIs.
  Validate headers, selected flags, executable file-backed entry, PT_LOAD
  bounds/alignment/permissions and overlaps through all twelve RAM views.
  Reject dynamic/TLS, EE/R5900, IRX, local/ROM/MMIO and bank-crossing loads.
- Rejection preserves CPU, RAM, local bytes, ROM and SIF. Success clears ROM,
  resets IOP, copies validated main-RAM segments and zeroes BSS; peer SIF
  attachment/data remain retained. Add guarded main-RAM bulk-copy APIs.
- Add original reproducible iop_smoke.elf (516 bytes), code/data/BSS segments
  and local stack. Guest executes ten instructions, v0=12345679, v1=1234,
  a0=0; DOWN verifies IOP ELF SMOKE PASS. All 17 EE ELFs and both ROMs retained.
- RIGHT loads ux0:data/VITASX2/iop.elf on a fresh standalone IOP; SELECT cancels,
  bounded to one million work attempts. Host --iop-elf and --iop-elf-check.
- Add 24 IOP groups (168 total), 12 file checks and five CLI cases, including
  transactional late failures, alias overlap, source ownership and bounded
  infinite loops. EE stays 370, SIF 64; CTest has 37 cases.
- VPK 02.90, title ID HNKVITA02, log test-0.29.0.log. Prior branches/VPKs kept.
  This is bare-metal static ELF loading, without OS startup, IRX relocation,
  BIOS/game boot, DMA or cycle-accuracy claims. Guest initializes SP/GP.

Device feedback for 0.28.0: exact 370 EE / 144 IOP / 64 SIF host matches;
all 17 EE ELFs, boot and smokes passed. Local stack matches host at 16
instructions, v0=12345679. EE median 4.128 MIPS (242243 us), range
4.124–4.130 (242142–242473 us), about -0.14% from 0.27.0. This series does
not demonstrate a material speed change. Version 0.29.0 device results are recorded above.

## 0.28.0 — 2026-11-10

- Add separately backed selected IOP local page 1f800000..1f800fff (4 KiB),
  with strict physical/KSEG0/KSEG1 aliases. The selection follows pinned
  PCSX2's page-0 default read/write path, not its entire hardware window.
- Support existing host/scalar/merge operations and selected interpreter
  fetch from this backing. Preserve scalar alignment EPC/BD, byte routing,
  strict page spans and first-half completion if a merge pair crosses out.
- CPU/boot reset clears the page; ROM installation/clear preserves it.
  Failed boot reset or ROM validation leaves bytes unchanged. No neighboring
  MMIO ports are opened or consumed by a local access.
- Add 24 IOP groups (144 total), including all byte values/aliases, endianness,
  boundaries, reset/ROM/bus isolation, scalar/merge rules, local fetch,
  guarded guest stack, IRQ handler saves and budget/verifier checks.
- DOWN/--iop-local-smoke adds a guest call with stack in the page: 16
  instructions, v0=12345679, a0=1234, SP=1f800ff0, RA=00010020.
- EE remains 370, SIF 64; CTest has 35 cases. Package 02.80, title ID
  HNKVITA02, log test-0.28.0.log. Previous branches/packages retained.
- No cache model, hardware load delay, new device controller, DMA, BIOS/game
  boot or cycle accuracy is claimed for this selected memory profile.

Device feedback for 0.27.0: exact 370 EE / 120 IOP / 64 SIF host matches;
all 17 ELFs, boot and smokes passed. Full joint runner output matches host.
EE median 4.134 MIPS (241908 us), range 4.127–4.138 (241686–242301 us),
about +0.04% from 0.26.0: no demonstrated material speed change.
Version 0.28.0 device results are recorded above.

## 0.27.0 — 2026-11-10

- Add CooperativeRunner: bounded alternating EE/IOP step attempts, persistent
  next turn across calls, per-core work counts and immediate completion/fault/
  cancellation reporting. BREAK cores are skipped; stopped cores never wake
  automatically. Zero work leaves CPUs, SIF and turn order untouched.
- Add joint polling and IRQ exchanges without a host phase script. The new
  IOP IRQ fixture remains in a guest wait loop until its handler replies.
  Both starting orders complete through real guest accesses; default EE-first
  polling executes EE=22 / IOP=17, IRQ EE=24 / IOP=24 plus one entry attempt.
- Add 16 SIF groups (64 total) covering fairness, terminal states, bounded
  infinite loops, error propagation, queued signals, budgets 1..32 for either
  starting core, public step equivalence and verifier negative controls.
  Preserve valid IOP Cause.BD history in the joint IOP-first verifier.
- DOWN and --sif-runner-smoke add SIF RUNNER SMOKE PASS after the existing
  smokes. EE remains 370, IOP 120; CTest has 34 cases. VPK 02.70, title ID
  HNKVITA02, log test-0.27.0.log. Previous branches/packages retained.
- This is a cooperative work runner without hardware CPU clock ratio,
  peripheral event timing or cycle accuracy. No DMA or BIOS/game boot added.

Device feedback for 0.26.0: exact 370 EE / 120 IOP / 48 SIF host matches;
all 17 ELFs, boot and smokes passed. Merge smoke 18 instructions, v0=89abcdef.
EE median 4.132 MIPS (241998 us), range 4.130–4.137 (241718–242142 us),
about +0.07% from 0.25.0: no demonstrated material speed change.
Version 0.27.0 device results are recorded above.

## 0.26.0 — 2026-11-10

- Add separately implemented IOP LWL/LWR/SWL/SWR byte merges. Loads accept
  RAM/installed ROM; stores preflight writable RAM. Preserve unrelated bytes,
  r0 validation and repeated-register address/source values using defined
  unsigned shifts. Existing scalar alignment exception behavior is unchanged.
- Reject merge transactions to MMIO before any read/write side effect. This
  prevents I_CTRL consumption and accidental INTC/SIF command modifications.
  Invalid backing reports the original effective address without fabricated
  alignment exceptions. Pairs commit independently, including boundary faults.
- Add 24 IOP groups (120 total) with an independent byte-routing oracle,
  all 8-bit lane values, aliases, RAM/ROM edges, pairs/orders, r0, slots,
  signed offsets/wrap, MMIO guards and budget/verifier checks.
- Add an original 18-instruction unaligned copy smoke: v0=v1=89abcdef,
  guarded source/destination bytes preserved. DOWN and --iop-merge-smoke.
- EE stays 370, SIF 48; 33 CTest cases. VPK 02.60, log test-0.26.0.log,
  title ID HNKVITA02. Existing branches and packages retained.
- Immediate-load interpreter profile retained. No hardware load-delay,
  new devices, DMA, cycle scheduler, BIOS boot or game support is claimed.

Device feedback for 0.25.0: exact 370 EE / 96 IOP / 48 SIF host matches;
all 17 ELFs, boot and smokes passed. SBUS exchange EE=15, IOP=22, one IRQ.
EE median 4.129 MIPS (242178 us), range 4.125–4.134 (241900–242439 us),
about -0.05% from 0.24.0: no demonstrated material speed change.
Version 0.26.0 device results are recorded above.

## 0.25.0 — 2026-11-10

- Add selected word SIF CTRL at EE 1000f240 / IOP 1d000040, with distinct
  forced read masks, EE raw bit-8 assignment and IOP grouped low-field writes.
  Reject EE PS1 reset bit 19 before any state change or notification.
- EE CTRL bit 18 queues a coalescing IOP SBUS notification. At the next
  advancing IOP boundary it latches INTC source 1 and uses existing IRQ gates,
  precise EPC/BD, RAM/BEV vectors and JR/RFE. No CPU pointers are stored in SIF.
- CPU resets retain the shared queue; bus reset clears it without erasing an
  already latched controller source. Zero/stopped work cannot consume it.
- Add 24 CTRL/SBUS groups (48 SIF total) and an original IRQ-driven exchange:
  EE 15 instructions, IOP 22, both v0=12345679, one acknowledged SBUS IRQ.
  Test gates, rejection, grouped commands, ownership, slots, repeated signals,
  RAM/ROM handlers and budgets. EE stays at 370, IOP at 96; CTest has 32 cases.
- DOWN appends SIF IRQ SMOKE PASS; host adds --sif-irq-smoke. Package 02.50,
  log test-0.25.0.log, title ID HNKVITA02. Prior version branches/VPKs retained.
- No DMA/FIFO, PS1 mode, reverse IRQ, hardware clock scheduling or BIOS/RPC
  compatibility is added. The notification boundary is an explicit lab policy.

Device feedback for 0.24.0: all 370/370 EE, 96/96 IOP, 24/24 SIF groups,
17 ELFs, EE boot and all smokes passed. EE median 4.131 MIPS (242058 us),
range 4.126–4.137 (241742–242379 us), practically unchanged from 0.23.0.
Version 0.25.0 device results are recorded above.

## 0.24.0 — 2026-11-10

- Connect EE and IOP through an optional shared-owned four-word SIF register
  block: EE 1000f200/10/20/30 and IOP 1d000000/10/20/30, with KSEG aliases.
  MSCOM carries the EE command; SMCOM the IOP response. EE sets MSFLG and
  clears SMFLG; IOP clears MSFLG and sets SMFLG. Only exact words are selected.
- Preserve separate CPU RAM and reset behavior; CPU resets retain the shared
  attachment and bus contents. An explicit bus reset clears the four words.
  Host ownership is safe after one CPU detaches. No CTRL, DMA/FIFO, IRQ or RPC.
- Route SIF only through data-access fallback paths; instruction fetch remains
  RAM/ROM only. Reject partial/merge/wide accesses before flag effects. Keep
  EE hot fields at their prior offsets and place the bus owner in cold state.
- Add an original guest command/reply/acknowledgement smoke: EE 13 instructions,
  IOP 11, both v0=12345679. Fixed host phases do not claim a cycle scheduler.
- Add separate SIF SELFTEST 24/24, including full low-half flag corpora, aliases,
  lifetimes/reset, CPU loads/stores, faults, delay slots, budgets and negative
  verifier controls. EE remains 370 and IOP 96; CTest now has 31 cases.
- Automatic/CROSS tests add SIF; DOWN adds the shared exchange after IOP smokes.
  Host adds --sif-selftest / --sif-smoke. Test attachments are restored before
  the EE benchmark. Package 02.40, log test-0.24.0.log, title ID HNKVITA02.

Device feedback for 0.23.0: all 370/370 EE groups, 96/96 IOP groups, 17 ELFs,
EE boot ROM and four IOP smokes passed. EE median 4.131 guest MIPS (242068 us),
range 4.125–4.134 (241910–242417 us), about 0.10% below 0.22.0. No material
speed change demonstrated. Device testing for 0.24.0 is recorded above.

## 0.23.0 — 2026-11-10

- Add exact 32-bit IOP INTC STAT/MASK/CTRL at 1f801070/74/78 with KSEG aliases.
  STAT acknowledges by AND; MASK/CTRL assign full words; a guest CTRL read
  returns the value and clears it, including LW to r0. Host inspection is
  non-consuming; guest loads use bus_read. MMIO cannot be instruction-fetched.
- Add synthetic raw latching and live Cause.IP2. Pending requires nonzero
  CTRL and STAT/MASK overlap; IEc/IM2 gate delivery at instruction boundaries.
  Entry counts no instruction, preserves precise EPC/BD and uses existing
  RAM/BEV vectors and KU/IE stack. A pending level retriggers after RFE.
- Add 24 INTC/IRQ groups (96 IOP groups total), including full low-half
  command corpora, gates, read effects, slots, handlers, budgets and verifier
  negatives. EE retains 370 groups. CTest now runs 29 cases.
- Add original 16-instruction IOP IRQ smoke, DOWN after previous IOP tests
  and host --iop-interrupt-smoke: v0=3579, one acknowledged IRQ and JR/RFE
  return. Live Cause becomes zero; the immutable event retains IP2=400.
- Use package 02.30 and test-0.23.0.log, preserving title ID HNKVITA02 and
  versioned VPKs. Each new release is developed in a separate branch.
- Preserve EE execution/benchmark code, all 17 ELF payloads and both ROM
  generators. Peripheral routing, subword INTC, software IRQ dispatch, device
  timing, DMA/SIF and EE synchronization remain outside this selected profile.

Device feedback for 0.22.0: all 370/370 EE groups, 72/72 IOP groups, 17 ELFs,
EE boot ROM and three IOP smokes passed. EE median 4.135 guest MIPS (241832 us),
range 4.129–4.136 (241755–242164 us), about 0.15% above 0.21.0. No material
speed change demonstrated. Device testing for 0.23.0 is recorded above.

## 0.22.0 — 2026-11-10

- Add an owned, exact-size 4 MiB IOP ROM with physical/KSEG0/KSEG1 aliases,
  byte/halfword/word loads and instruction fetch. Writes and fake aliases reject.
  Lab reset retains ROM; clear_rom unmaps it. Installation is transactional.
- Add selected reset_boot: PC=bfc00000, Status=00400000, PRId=1f and vector mode,
  with cleared CPU/RAM. Missing ROM rejects before mutation. No device reset,
  cache behavior or shared EE/IOP BIOS allocation is claimed.
- Add 24 ROM/boot groups (72 IOP groups total), including next-region fetch
  rules, ROM BEV handlers, ownership/protection, budgets 1..48 and verifier
  negative controls. EE retains 370 groups. CTest now has 28 cases.
- Share the exact-size file reader with IOP; test invalid paths/sizes and
  transactionality independently. Add --iop-boot-smoke / --iop-boot-file-check.
- Bundle an original iop_boot.rom, generated and checked at build time. DOWN
  runs it after the two existing IOP smokes: 44 instructions, v0=2469 and one
  BEV SYSCALL handled in ROM before JR/RFE returns to RAM. No Sony BIOS used.
- Use package 02.20 and test-0.22.0.log; title ID remains HNKVITA02. EE execution,
  benchmark workload, all 17 ELF payloads and original EE boot ROM are preserved.

Device feedback for 0.21.0: 370/370 EE groups, 48/48 IOP groups, all 17 ELFs,
BOOT ROM and both IOP smokes passed. EE median 4.129 guest MIPS (242194 us),
range 4.125–4.135 (241833–242424 us), about 0.05% below 0.20.0. No material
speed change demonstrated. Device testing for 0.22.0 is recorded above.

## 0.21.0 — 2026-11-10

- Add selected independent IOP CP0 state: MFC0 Status/Cause/EPC/BadVAddr/PRId,
  MTC0 Status/EPC and canonical RFE. Lab reset retains entry 0x10000 and
  zero Status; this is not the IOP hardware reset profile.
- Add SYSCALL, checked ADD/ADDI/SUB overflow and fetch/data alignment exceptions,
  including zero destinations, precise EPC/BD, BadVAddr and the R3000A KU/IE
  stack. Default diagnostic stops remain; vector mode enters 0x80000080 or
  BEV 0xbfc00180. Missing ROM/MMIO and unknown forms still stop explicitly.
- Discard pending branch targets on exception entry; nested exceptions replace
  EPC and clear stale BD for a non-slot fault. Keep an immutable event snapshot.
- Add 24 IOP exception groups (48 total), an original 9-instruction SYSCALL /
  RAM handler / JR-RFE smoke and verifier negative controls. DOWN runs both
  IOP smokes; host adds --iop-system-smoke. CTest now has 25 cases.
- Preserve EE execution and benchmark code, 370 EE groups, all 17 ELF payloads
  and the 46-instruction boot ROM. No IOP IRQ, BIOS/IRX, devices or EE bus
  scheduling is added. BREAK stays a lab completion marker.
- Use package 02.10 and test-0.21.0.log; title ID remains HNKVITA02.

Device feedback for 0.20.0: 370/370 EE groups, 24/24 IOP groups, all 17 ELFs,
BOOT ROM and IOP smoke passed. Five EE benchmark runs: median 4.131 guest MIPS
(242067 us), range 4.126–4.134 (241914–242353 us). About 0.08% above 0.19.0,
with no material speed change demonstrated. Device testing for 0.21.0 is recorded above.

## 0.20.0 — 2026-11-10

- Add an independent RAM-only IopCpu with 32-bit GPR/HI/LO and its own 2 MiB
  allocation, mirrored through physical/KSEG0/KSEG1 8 MiB windows. Reject unknown
  memory, alignment errors and cross-backing-bank host spans explicitly.
- Add 50 selected instruction forms: nontrapping ALU/immediates, shifts,
  multiply/divide, HI/LO transfers, branches/links with delay slots and aligned
  scalar memory. Loads use selected immediate visibility, not hardware load
  latency. Trapping arithmetic, CP0/COP2, merge memory and unknown forms reject.
- Add 24 separately reported IOP groups, including shift counts, division edges,
  mirrors, canonical encodings, budgets, delay/link aliasing, memory guards,
  EE isolation and smoke-verifier negative controls. EE stays at 370 groups.
- Add an original 409-instruction IOP smoke (sum 5050 and RAM transfers), DOWN
  on Vita and host --iop-smoke / --iop-selftest. Automatic/CROSS tests run both
  suites with separate totals. CTest now runs 24 cases.
- Preserve EE execution code, benchmark setup/scheduling, all 17 ELF bytes and
  the original 46-instruction boot ROM. IOP is not connected to the EE bus,
  ROM probe, interrupt logic or event scheduler; no IOP BIOS/IRX boot is added.
- Use log test-0.20.0.log, package 02.00 and title ID HNKVITA02. The separate
  2 MiB IOP allocation is scoped to its tests/smoke, not EE benchmark runs.

Device feedback for 0.19.0: 370/370 groups, all seventeen ELFs and file-backed
BOOT ROM passed on PCH-2000 / actual firmware 3.65. All five benchmark runs
passed: median 4.128 guest MIPS (242271 us), range 4.126–4.131
(242064–242385 us), about 0.2% above 0.18.2. No new slowdown in this series.
Device testing for 0.20.0 is recorded above with the 0.21.0 changes.

## 0.19.0 — 2026-11-10

- Add naturally aligned 8/16-bit INTC accesses alongside existing 32-bit words.
  Reads select little-endian lanes. Writes truncate the source, shift it into
  the selected lane and issue a zero-filled W1C/XOR command, never a RAM-style
  read/modify/write. Upper MASK lanes read zero and cannot change low mask bits.
- Preserve all three aliases, scalar alignment exceptions, zero-register rules,
  raw latch/IRQ entry policy and transactional RAM/ROM isolation. Merge, 64-bit
  and quadword INTC accesses remain explicit lab errors.
- Keep the inactive-line execution loop; SB/SH use its existing scalar-store
  yield contract when a MASK write activates a request.
- Add 14 lane groups plus two step/run differential groups (370 total), covering
  exhaustive byte and halfword commands, signs, aliases, r0/repeated registers,
  alignment/bounds, source truncation, delayed/annulled stores and CPU delivery.
- Add intc_lanes.elf: 40 instructions, 48 verified scratchpad bytes, final STAT=0,
  MASK/a0=0x300, pending=false and v0=0. TRIANGLE runs 17 ELFs; CTest has 22 cases.
- Preserve all 16 prior ELF bytes and original 46-instruction boot.rom.
- Use log test-0.19.0.log, package 01.90 and title ID HNKVITA02.
- Live devices, cycle-accurate scheduling, full PS2 BIOS boot and games remain
  unimplemented; synthetic raw latch positions are not peripheral source IDs.

Device feedback for 0.18.2: 354/354 groups, all sixteen ELFs and file-backed
BOOT ROM passed on PCH-2000 / actual firmware 3.65. All five benchmark runs
passed: median 4.118 guest MIPS (242811 us), range 4.114–4.122
(242573–243052 us), 7.1% above 0.18.1 and about 1.6% below 0.17.0.
Much of the loss recovered in this series. Subsequent 0.19.0 device results are above.

## 0.18.2 — 2026-11-10

- Split public boundary-aware step() from a noinline instruction decoder.
  While the raw INTC line is clear, run() calls the decoder directly without
  a per-instruction line check. While active, retain live Status checks.
- Scalar stores yield the decoder loop if INTC is active after the write, so
  MASK activation is polled before the following instruction. A completed store
  consumes one work unit/instruction; yielding adds no work unit or Stop state.
  Retain step() return semantics, delay slots, budgets, IRQ entry and ERET.
- Add eight differential groups (354 total): compare run() with bounded public
  steps for every budget 0–24 across branch, MASK, zero-store, SWC1/KSEG1,
  delay/likely, EI/acknowledgement/ERET and between-call host request scenarios.
  Compare full register/control records and RAM markers using one CPU on Vita.
- Keep all 16 ELF bytes, original 46-instruction boot ROM, 21 CTest cases and
  benchmark setup/scheduling unchanged. Record ARM/native observations in
  builds/performance-0.18.2.json; native speed is not a Vita performance result.
- Use log test-0.18.2.log, package 01.82 and title ID HNKVITA02.
- This optimization relies on the current single-threaded, synthetic-source
  model. Future devices/schedulers that activate INTC must yield the direct loop.

Device feedback for 0.18.1: 346/346 groups, all sixteen ELFs and file-backed
BOOT ROM passed on PCH-2000 / actual firmware 3.65. All five benchmark runs
passed: median 3.845 guest MIPS (260096 us), range 3.843–3.846
(260010–260223 us), about 0.5% below 0.18.0 and 8.2% below 0.17.0.
The cold-helper layout change did not recover throughput in this series.
Subsequent 0.18.2 device results are above.

## 0.18.1 — 2026-11-10

- Mark the existing out-of-line INTC entry helper as gnu::cold. In the pinned
  VitaSDK GCC 15.2 build, IRQ-call placement moves away from common decode and
  normal RAM-success fetch again falls through directly to the instruction load.
- Preserve the pending-line check, all IRQ/Status/EPC/BD/ERET behavior, object
  offsets, 40-byte local stack and work budgets. No feature is disabled.
- Keep 346 groups, 16 byte-identical ELFs, 21 CTest cases and the original
  46-instruction boot ROM. Keep benchmark instructions and Vita scheduling fixed.
- Record ARM layout observations and a native alternating A/B comparison in
  builds/performance-0.18.1.json. Native results do not establish Vita recovery.
- Use log test-0.18.1.log, package 01.81 and title ID HNKVITA02.

Device feedback for 0.18.0: 346/346 groups, all sixteen ELFs and file-backed
BOOT ROM passed on PCH-2000 / actual firmware 3.65, including INTC dispatch and
ERET recovery. All five benchmark runs passed: median 3.865 guest MIPS
(258759 us), range 3.861–3.869 (258445–259012 us), about 7.7% below 0.17.0.
The IRQ check and changed ARM block layout are possible contributors, not a
proven complete explanation. Subsequent 0.18.1 device results are above.

## 0.18.0 — 2026-11-10

- Accept synthetic pending INTC at instruction boundaries using live IE/EIE/IM2
  gates and EXL/ERL suppression. Cache the raw line in existing object padding;
  retain RAM/PC field offsets and the out-of-line ROM fetch path.
- Record Cause.IP2/ExcCode=0, EPC/BD and EXL; select 0x80000200 or BEV 0xbfc00400.
  Diagnostic mode stops before fetch; vector mode discards the pending branch.
  Entry uses one bounded work step and zero guest instructions. Keep general
  synchronous exception handling separate and retain BadVAddr/unrelated state.
- Leave STAT latched until guest acknowledgement. ERET can retrigger an uncleared
  line; EXL suppresses recursive entry. Test guest EI/DI/Status/MASK transitions.
- Add 18 groups (346 total), including gate truth tables, alias/cache changes,
  RAM/ROM handlers, missing vectors, W1C/ERET, delays/BD, likely annulment,
  fetch ordering, zero/stopped budgets and lab/boot/ELF reset isolation.
- Add interrupt.elf and original IRQ handler: 23 instructions, 20 verified
  scratchpad bytes, v0=0x2468, Cause/a0=0x400, Status=0x10401, one dispatched
  event and cleared STAT. TRIANGLE runs sixteen ELFs; CTest has 21 cases.
- Keep all 15 prior ELF bytes and original 46-instruction boot.rom unchanged.
- Use log test-0.18.0.log, package 01.80 and title ID HNKVITA02.
- This selected boundary profile has no cycle/event scheduler, four-cycle timing,
  counter HOLD effects, live peripheral routing, DMA IRQs or full PS2 system.

Device feedback for 0.17.0: 328/328 groups, all fifteen ELFs and file-backed
BOOT ROM passed on PCH-2000 / actual firmware 3.65. All five benchmark runs
passed: median 4.187 guest MIPS (238831 us), range 4.172–4.192
(238532–239674 us), about 0.6% below the prior series; cause not established.
Subsequent 0.18.0 device results are above.

## 0.17.0 — 2026-11-10

- Add a limited 32-bit INTC register bank: STAT at 0x1000f000 uses write-one-to-
  clear; MASK at 0x1000f010 toggles its low 16 bits with XOR. Physical/KSEG0/KSEG1
  aliases share state; both reset profiles clear it. Preserve hot CPU/RAM offsets.
- Expose explicit synthetic raw latch injection (positions 0–31) and a raw
  pending query. Do not assign peripheral source IDs, dispatch CPU IRQs, alter
  Cause, schedule devices, or invent timing.
- Reject subword/doubleword/quadword/merge MMIO accesses before device effects;
  preserve scalar alignment exceptions. Exclude MMIO from fetch, ELF and RAM
  bulk helpers. Extend transactional ROM file snapshots with INTC state.
- Add 16 groups (328 total), including exhaustive low-16 W1C/XOR patterns,
  aliases, sizes, signs, r0, reset, budgets, delay slots, likely annulment,
  alignment and transactional ELF rejection.
- Add intc.elf: 28 instructions, seven checked scratchpad words, final STAT=0,
  MASK=4, pending=false, v0=0, a0=4. TRIANGLE runs fifteen ELFs; CTest has 20 cases.
- Keep the original boot.rom bytes and 46-instruction file-backed L test unchanged.
- Use log test-0.17.0.log, package 01.70 and title ID HNKVITA02.
- CPU IRQ delivery, live devices, PS2 BIOS boot and games remain unimplemented.

Device feedback for 0.16.0: 312/312 groups, all fourteen ELFs and file-backed
BOOT ROM passed on PCH-2000 / actual firmware 3.65. All five benchmark runs
passed: median 4.213 guest MIPS (237378 us), range 4.212–4.215
(237263–237401 us). No slowdown relative to 0.15.0 in this series.
Subsequent 0.17.0 device results are above.

## 0.16.0 — 2026-11-10

- Add writable CP0 Config with pinned mask `(value & ~0xfc0) | 0x440`; MFC0 reads
  the stored value. Both reset profiles restore 0x440. Keep Config storage after
  scratchpad to preserve hot CPU field offsets; no cache/mode behavior is added.
- Add canonical EI/DI with EIE-only changes, gated by KSU/EDI/EXL/ERL. Preserve
  IE and unrelated state. Do not schedule or dispatch IRQs or invent timing.
- Add 14 groups (312 total): all 65536 Config low words, random/high/sign bits,
  resets, zero/alias transfers, full EI/DI truth tables, malformed encodings,
  delay-slot/budget/likely behavior and an exception-handler/ERET chain.
- Replace the old unsupported-Config-write check with positive masking checks;
  strengthen ROM I/O state snapshots with a nondefault Config value.
- Add control.elf: 31 instructions, 28 checked scratchpad bytes, final Config
  0x440 and Status 0x20010. TRIANGLE runs fourteen ELFs; CTest has 19 cases.
- Keep the original 4 MiB boot.rom and 46-instruction L test unchanged.
- Use log test-0.16.0.log, package 01.60 and title ID HNKVITA02.
- Full CP0 privilege, caches, IRQs, PS2 BIOS boot and games remain unimplemented.

Device feedback for 0.15.0: 298/298 groups, all thirteen ELFs and file-backed
BOOT ROM passed on PCH-2000 / actual firmware 3.65. All five benchmark runs
passed: median 4.190 guest MIPS (238685 us), range 4.187–4.197
(238278–238828 us), effectively unchanged from 0.14.0. Subsequent 0.16.0 device results are above.

## 0.15.0 — 2026-11-10

- Add transactional raw ROM file loading with exact 4 MiB size, seek/read/EOF
  checks and explicit allocation errors. Rejection preserves CPU/RAM/old ROM;
  successful installation copies bytes without resetting execution state.
- Generate an original boot.rom on each build and verify its exact bytes. Include
  it in the VPK. L now reads app0:boot.rom before the existing 46-instruction test.
- Add UP / host --rom-probe external execution from a raw image, with the same
  limited reset, explicit stop reasons, one-million-instruction cap and SELECT
  cancellation on Vita. No external probe receives a compatibility PASS result.
- Add host --boot-file-check and 12 native transactional I/O checks plus three
  CLI controls. Run core, host and file-test code under sanitizers (18 CTest cases).
- Keep 298 CPU groups, thirteen ELF programs and the existing RAM fetch path.
- Use log test-0.15.0.log, package 01.50 and title ID HNKVITA02.
- Reading ROM bytes does not implement PS2 BIOS boot, devices or game support.

Device feedback for 0.14.0: 298/298 groups, all thirteen ELFs and the 46-instruction
BOOT ROM test passed on PCH-2000 / actual firmware 3.65. All five benchmark runs
passed: median 4.192 guest MIPS (238578 us), range 4.190–4.194
(238448–238649 us), effectively unchanged from 0.13.1. Subsequent 0.15.0 device results are above.

## 0.14.0 — 2026-11-10

- Add an explicit limited ROM start profile: PC=0xbfc00000, Status=0x70400004,
  FCR31=0x01000001, zeroed CPU/RAM/scratchpad and retained ROM. Require an
  installed image and preserve state on rejected boot-reset requests.
- Add read-only MFC0 Config=0x440 in both profiles; Config writes remain
  unsupported. Existing ELF reset semantics and RAM fetch optimization remain.
- Add an original synthetic boot ROM that probes reset values, copies four
  instructions into initially empty RAM, and returns via ErrorEPC/ERET.
  Check 46 instructions, 20 scratchpad bytes, 16 RAM bytes and final CPU state.
- Add L-button / host --boot-smoke diagnostics and 13 groups (298 total),
  covering reset/lifetime, Config, budgets, ERL rejection and negative controls.
- Keep thirteen ELF programs unchanged. No external BIOS loader, full hardware
  reset, device emulation or game compatibility is added.
- Use log test-0.14.0.log, package 01.40 and title ID HNKVITA02.

Device feedback for 0.13.1: 285/285 groups and all thirteen ELFs passed on
PCH-2000 / actual firmware 3.65. All five benchmark runs passed: median 4.191
guest MIPS (238580 us), range 4.190–4.195 (238388–238661 us), 10.8% above 0.13.0
and about 1% above 0.12.0. Speed recovered in this series; code layout need not
be the only runtime factor. Subsequent 0.14.0 device results are above.

## 0.13.1 — 2026-11-10

- Move ROM instruction lookup to a separate noinline helper, retaining the
  RAM-first path. ARMv7 GCC disassembly shows a straight RAM-success path
  without ROM lookup and a smaller local stack reservation (44 to 40 bytes).
- Address a suspected contributor to 0.13.0's measured speed regression;
  restoration of Vita performance remains unverified until device testing.
- Keep all CPU/memory semantics, 285 self-test groups and thirteen ELF programs.
  Keep the benchmark loop, warm-up, five runs and controller/yield cadence.
- Record an alternating native Release A/B run as supplementary evidence,
  not a prediction of ARM results. Record all samples in the performance JSON.
- Use log `test-0.13.1.log`, package `01.31`, and the same `HNKVITA02` title ID.

Device feedback for 0.13.0: 285/285 groups and all thirteen ELFs passed on
PCH-2000 / actual firmware 3.65. Five benchmark runs passed: median 3.782 guest
MIPS (264385 us), range 3.770–3.827 (261323–265279 us), about 8.9% below 0.12.0's
4.151 MIPS. ROM/BEV/ERET results were correct. Changes in ARM code layout are
a candidate explanation; other runtime factors are not ruled out.
Subsequent 0.13.1 device results are above.


## 0.13.0 — 2026-11-10

- Add an optional 4 MiB read-only EE ROM with physical, KSEG0 and KSEG1 aliases.
  Allow instruction fetch and implemented data loads through those aliases.
- Add exact-size, copying ROM installation with transactional rejection, explicit
  unload and reset retention. A validated ELF starts a separate session without
  ROM; invalid ELF input preserves the installed image and CPU/RAM state.
- Reject scalar/COP1, SQ and unaligned merge stores before ROM mutation, with
  explicit lab stops rather than invented CP0 protection exceptions.
- Add 20 groups (285 total) for boundaries, aliases, ownership/lifetime, read/write
  forms, ROM fetch, BEV/ERET, delay slots and ELF session isolation.
- Add `rom_vector.elf`: a RAM caller, original synthetic ROM routine/BEV handler,
  22 executed instructions and checks of 12 scratchpad bytes plus CP0 state.
  TRIANGLE runs thirteen ELFs. No Sony BIOS data or BIOS-file UI is included.
- Use log `test-0.13.0.log`, package `01.30` and the same `HNKVITA02` title ID.
- This is memory/exception infrastructure, not a PS2 boot/reset implementation.
  IOP/VUs, devices, graphics/audio, JIT and game execution remain unimplemented.

Device feedback for 0.12.0: 265/265 groups and all twelve ELFs passed on PCH-2000 /
actual firmware 3.65. Five benchmark runs passed: median 4.151 guest MIPS
(240885 us), range 4.149–4.158 (240525–241048 us), about 0.2% above 0.11.0's
series median. The cause is not established. Subsequent 0.13.0 device results are above.


## 0.12.0 — 2026-11-09

- Add PMADDW/PMSUBW and their helpers: 99 imported MMI functions total.
- Retain the pinned interpreter's unusual high-word division by 2^32-1 and
  lower-bank, operand-order-dependent PMADDW correction. Explicitly define
  originally undefined signed shifts/overflows using modular intermediates,
  signed interpretation and low-word sign extension. These hardware quirks
  and the chosen overflow profile remain unverified on PS2 hardware.
- Add 16 groups (265 total), with 944 exact big-integer reference input sets
  per instruction, both banks, aliases, zero destinations, negative quotients,
  wraparound, carry/borrow separation, delay slots and dependent instructions.
- Add `word_mac.elf`: 30 instructions, 144 checked scratchpad bytes and exact
  HI/LO/scalar/exception checks. TRIANGLE runs twelve bundled ELFs.
- Replace obsolete unsupported-instruction checks with reserved MMI2 controls.
- Use log `test-0.12.0.log`, package `01.20`, and the same `HNKVITA02` title ID.
- PS2 boot, devices, graphics/audio, JIT and game execution remain unimplemented.

Device feedback for 0.11.0: 249/249 groups and all eleven ELFs passed on PCH-2000 /
actual firmware 3.65. Five benchmark runs passed: median 4.142 guest MIPS
(241404 us), range 4.130–4.148 (241053–242125 us), about 0.7% above 0.10.0's
series median. The cause is not established. Subsequent 0.12.0 device results are above.

## 0.11.0 — 2026-11-09

- Add PHMADH/PHMSBH from the pinned interpreter, with exact pair-result and
  odd-product/complement HI/LO mapping. Define PHMADH's product-sum wraparound
  using checked unsigned 32-bit addition in the extractor; upstream is unchanged.
- Add QFSRV for SA=0..15, including zero and the 64-bit boundary. Explicitly
  reject other SA values before writes; their hardware behavior is unverified.
- Import 97 MMI functions in total. PMADDW/PMSUBW remain unsupported.
- Add 13 groups, totaling 249, for edge/random products, all supported byte
  offsets, aliases, HI/LO preservation, invalid offsets and SA/delay-slot chains.
- Add `horizontal.elf`: 32 instructions and exact checks of 144 scratchpad
  bytes, HI/LO, SA and scalar results. TRIANGLE now runs eleven bundled ELFs.
- Use log `test-0.11.0.log` and package `01.10`; retain `HNKVITA02` for upgrades.
- PS2 boot, devices, graphics/audio, JIT and games remain unimplemented.

Device feedback for 0.10.0: 236/236 groups and all ten ELFs passed on PCH-2000 /
actual firmware 3.65. All five benchmark runs passed: median 4.115 guest MIPS
(243007 us), range 4.111–4.118 (242856–243230 us), about 0.3% below the 0.9.0
series median. The cause is not established. Subsequent 0.11.0 device results are above.

## 0.10.0 — 2026-11-09

- Add MADD/MSUB/MADDA/MSUBA.S using separately rounded multiply and add/subtract
  stages. Define quiet intermediate clamping/flushing and final-stage O/U flag
  updates explicitly; preserve ACC for FPR destinations and support aliases.
- Add RSQRT.S with separately rounded nearest-even root/division stages and
  documented negative/zero-root I/D behavior. Preserve ACC and unrelated flags.
- Reuse the existing pinned SoftFloat primitives; no fused FMA is compiled.
- Add 20 groups, totaling 236, with 656 independent composed-stage vectors each
  for MADD/MSUB/RSQRT plus directed rounding, flags, alias and delay checks.
- Add `composed.elf`, checking 35 instructions, 40 scratchpad bytes, ACC and
  flag transitions. TRIANGLE now runs ten bundled ELFs.
- Use log `test-0.10.0.log`; advance Vita package from `00.90` to `01.00` while
  the lab version remains 0.10.0. Keep `HNKVITA02` for installation over 0.9.0.
- Complete PS2 FPU hardware accuracy, PS2 boot, devices and games remain unimplemented.

Device feedback for 0.9.0: 216/216 groups and all nine ELFs passed on PCH-2000 /
actual firmware 3.65. Five benchmark runs passed: median 4.126 guest MIPS
(242365 us), range 4.124–4.135 (241866–242474 us), about 0.4% above the previous
series median. Subsequent 0.10.0 device results are above.

## 0.9.0 — 2026-11-09

- Add DIV.S/SQRT.S with explicit nearest-even rounding and the documented
  divide-unit normalization/output profile. SQRT uses the EE ft source field.
- Add current I/D and sticky SI/SD behavior, signed-zero handling, signed-Fmax
  zero-division results and sqrt(abs) results for negative nonzero operands.
  Preserve O/U, unrelated flags, ACC and backend environment state.
- Extend the same pinned SoftFloat subset by six original files for DIV/SQRT
  and reciprocal approximation helpers. Verify all 26 upstream file hashes.
- Add 16 groups, totaling 216, using 656 exact-rational DIV vectors and 788
  exact squared-midpoint SQRT vectors plus directed state/encoding checks.
- Add `divide_unit.elf`, verifying 34 instructions, 48 scratchpad bytes,
  nearest rounding and successive I/D/sticky flag changes. TRIANGLE runs nine ELFs.
- Use log `test-0.9.0.log` and package `00.90`; keep `HNKVITA02`.
- Reciprocal sqrt, multiply-accumulate, full PS2 boot and games remain unsupported.

Device feedback for 0.8.0: 200/200 groups and all eight ELFs passed on PCH-2000 /
actual firmware 3.65. Five benchmark runs passed: median 4.108 guest MIPS
(243403 us), range 4.102–4.112 (243179–243789 us), about 0.7% below the prior
series median. The cause is not established. Subsequent 0.9.0 results are above.

## 0.8.0 — 2026-11-09

- Add ADD/SUB/MUL.S and ADDA/SUBA/MULA.S with a separate resettable FPU ACC.
  Use a documented normalized-input, chop/zero arithmetic profile, preserving
  aliases and unrelated state, clamping overflow and flushing tiny results.
- Vendor a pinned, unmodified Berkeley SoftFloat 3e ADD/SUB/MUL subset with
  upstream hash verification. Preserve its global rounding/tininess/exception
  state around calls. Include license/attribution materials in the VPK.
- Add explicit O/U current flags and SO/SU sticky flags for the lab profile.
  Exact PS2 FPU flag/multiply/extended-exponent behavior remains unverified.
- Add 20 test groups, totaling 200. Generate 656 independent exact-rational
  vectors per arithmetic operation, checking FPR/ACC variants, aliases and
  flags; add directed corner cases and backend environment preservation checks.
- Add `arithmetic.elf`, verifying 33 instructions, 36 scratchpad bytes,
  ACC, FPRs and flag transitions. TRIANGLE now runs eight bundled ELFs.
- Use versioned log `test-0.8.0.log` and package `00.80`; keep `HNKVITA02`.
- DIV/SQRT, fused arithmetic, full PS2 boot, graphics/audio and games remain unsupported.

Device feedback for 0.7.0: all 180 groups and seven ELFs passed on PCH-2000 /
actual firmware 3.65. All five benchmark runs passed; median 4.138 guest MIPS
(241667 us), range 4.125–4.149 (241033–242416 us). Subsequent 0.8.0 results are above.

## 0.7.0 — 2026-11-09

- Add CVT.S.W with fixed chop/zero rounding and CVT.W.S with truncation and
  signed saturation. Implement both with integer bit operations, preserving
  FCR31 and avoiding host float-to-integer range/rounding dependence.
- Add ten test groups, totaling 180: exact vectors, all signed 16-bit integers,
  power-of-two neighborhoods, exponent/mantissa boundaries, random patterns,
  flags, aliases, delay slots, malformed encodings and benchmark controls.
- Add `convert.elf`, checking 29 executed instructions, 32 scratchpad bytes,
  conversion results and unchanged FCR31. TRIANGLE now runs seven ELFs.
- Replace single benchmark timing with one validated warm-up and five validated
  timed runs on host/Vita; print individual results, median and range. SELECT
  still cancels on Vita; incomplete series do not produce BENCHMARK PASS.
- Strengthen benchmark validation to require exact instruction count, stop PC,
  result and clear exception state. Keep the same integer loop and Vita's
  4096-instruction scheduling/cancel checks; RAM setup stays outside the timer.
- Use versioned log `test-0.7.0.log` and package `00.70`; keep `HNKVITA02`.

Device feedback for 0.6.0: all 170 groups and six bundled ELFs passed on
PCH-2000 / actual firmware 3.65. Benchmark: 4.153 guest MIPS (240804 us),
about 1.3% below the prior single 0.5.0 measurement. A single run does not
establish a performance regression; 0.7.0 adds repeated measurements.
Subsequent 0.7.0 device results are above. General FPU arithmetic and PS2 games
were unsupported in 0.7.0.

## 0.6.0 — 2026-11-09

- Add 15 COP1 instructions: CFC1/CTC1, BC1F/T/FL/TL, ABS/MOV/NEG.S,
  MIN/MAX.S and C.F/EQ/LT/LE.S. Add raw FCR31 state and reset behavior.
- Retain pinned original PCSX2 FPU.cpp and extract eight selected operations
  with explicit CPU/control-state bindings; verify its hash during every build.
- Implement comparisons through integer keys with the pinned interpreter's
  denormal-to-zero and exponent-255-to-Fmax normalization, avoiding host FPU
  settings. Add COP1 branches to delay-slot rejection and normal branch handling.
- Add 26 self-test groups, totaling 170: bit-pattern/flag oracles, all control
  indices, branch conditions, annul, backward offsets, budgets and delay faults.
- Add `cop1.elf`, verifying 34 executed instructions, four branch kinds, raw
  payloads, control flags and 24 scratchpad bytes. TRIANGLE now runs six ELFs.
- Use versioned log `test-0.6.0.log` and package `00.60`; keep `HNKVITA02`.
- General FPU arithmetic, conversions, FPU exceptions and PS2 games remain
  unsupported. This is a control/bit/comparison subset, not a complete FPU.

Device feedback for 0.5.0: all 144 groups and five bundled ELFs passed on
PCH-2000 / actual firmware 3.65. Benchmark: 4.208 guest MIPS (237646 us),
essentially unchanged from 0.4.0 in single runs. The system ELF's one SYSCALL
was handled and returned through ERET as expected. Subsequent 0.6.0 results are above.

## 0.5.0 — 2026-11-09

- Add 27 selected PCSX2 MMI.cpp operations: scalar MADD/MADDU and bank-1
  arithmetic/moves, packed signed/unsigned products/division, PMADDUW,
  halfword multiply/accumulate/subtract, broadcast division, variable word
  shifts, PREVH, PMFHL and PMTHL. The imported MMI.cpp total is now 94.
- Adapt MADD/MADD1 to explicit unsigned 64-bit accumulation to avoid host
  signed-overflow UB while preserving modulo-2^64 results. Original sources
  remain unchanged; the checked transformation is part of the extractor.
- Add 33 test groups, totaling 144: per-op byte/scalar oracles with aliases,
  65536 PDIVBW divisors, saturation and overflow boundaries, reserved selectors,
  unsupported controls and branch-delay execution.
- Add `accumulator.elf`, a 26-instruction integration sequence with both HI/LO
  banks and 96 scratchpad bytes verified. All five ELF tests run from TRIANGLE.
- Use versioned log `test-0.5.0.log` and package `00.50`; keep `HNKVITA02`.
- PMADDW, PMSUBW, PHMADH, PHMSBH and QFSRV remain unsupported. No games,
  BIOS boot, rendering, audio, JIT or cycle-accurate pipeline are implemented.

Device feedback for 0.4.0: all 111 groups and four bundled ELFs passed on
PCH-2000 / actual firmware 3.65. The scalar benchmark reported 4.205 guest MIPS
(237822 us), essentially unchanged from 0.3.0 in single runs.
Subsequent 0.5.0 device results are recorded under 0.6.0 above.

## 0.4.0 — 2026-11-09

- Add 40 mechanically extracted PCSX2 MMI operations: wraparound and signed/
  unsigned saturation arithmetic, comparisons, min/max, clamped absolute value,
  immediate shifts, packed pixel conversion and leading-sign-bit count.
- Extend the extraction script to include required helpers and pass explicit
  CPU state through helper calls; retain pinned upstream source/hash verification.
- Add independent byte-lane/scalar reference tests, source/destination alias
  coverage, all encoded shift counts, all 262144 byte-saturation operand pairs,
  and all 65536 packed pixel round trips. Self-test now contains 111 groups.
- Add `packed.elf`, checking an 18-instruction arithmetic chain, register masks
  and 64 scratchpad result bytes. All four bundled ELF results are checked.
- Use versioned log `test-0.4.0.log` and package `00.40`; keep `HNKVITA02`.

PCH-2000 feedback for 0.3.0: 68/68 groups and all three ELF checks passed,
including the CP0 handler/ERET scenario. The loop benchmark reported 4.205
guest MIPS, versus 3.629 for 0.2.0 in single runs. Subsequent 0.4.0 device results
are recorded under 0.5.0 above.

## 0.3.0 — 2026-11-09

- Add separate 16 KiB scratchpad data memory with bounded scalar/merge/quadword accesses.
- Add selected MFC0/MTC0 registers and ERET, Status/EXL/ERL/BEV handling,
  general level-1 exception dispatch, and nested EPC/BD preservation.
- Keep diagnostic-stop mode by default; add an explicit vector mode for external
  ELFs and automatically enable it for the new bundled `system.elf`.
- Add a two-segment integration ELF that exercises scratchpad, SYSCALL, a RAM
  exception handler, EPC editing, and ERET; validate the complete final state.
- Extend self-tests from 49 to 68 groups. Keep executable ELF segments RAM-only.
- Keep per-group PASS results in the log and show a compact summary on Vita.
- Use `test-0.3.0.log`, package `00.30`, existing title ID `HNKVITA02`.

Device feedback: user confirms **PCH-2000**, with photo-reported firmware
`3.65 変革-2`. Version 0.2.0 passed all 49 groups and both bundled ELFs;
its loop benchmark reported 3.629 guest MIPS. The firmware API returned 3.74,
consistent with possible version spoofing. Subsequent 0.3.0 device results are above.

## 0.2.0 — 2026-11-09

- Add 27 mechanically extracted PCSX2 MMI operations with alias/zero-register checks.
- Implement LQ/SQ and eight little-endian unaligned scalar merge operations.
- Implement six checked integer arithmetic operations, 12 traps, and SYSCALL
  diagnostic exception snapshots with EPC/BD/BadVAddr. No CP0 vector dispatch yet.
- Add raw COP1 register/memory transfers; FPU arithmetic remains unsupported.
- Expand the self-test from 27 to 49 groups, including all 108 MMI destination cases.
- Add a 22-instruction bundled integration ELF with exact result checking.
- Make host ELF checks require correct stop, PC, instruction count and registers.
- Log reported device/firmware and write `test-0.2.0.log`, preserving the older log.
- Keep title ID `HNKVITA02`, bump package version to `00.20`.

Device feedback for 0.1.0: all 27 checks passed; the bundled smoke ELF returned
5050 after 403 instructions. The loop benchmark reported 3.760 guest MIPS.
At this release's creation, the firmware photo showed `3.65 変革-2` and the exact
model was unconfirmed. Subsequent device results and PCH-2000 confirmation are above.
