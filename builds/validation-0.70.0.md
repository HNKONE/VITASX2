# 0.70.0 development validation — 2026-11-13

Candidate publication remains false. No physical Vita test is requested for
this intermediate source stage; the last accepted device milestone remains0.63.0.

Local Release and Debug ASan/UBSan each passed all83 configured CTest cases
without failures, skipped or missing checks. Both builds were warning-free. New coverage contains44 semaphore groups;
black-box qualification now contains38 checks. The existing44 INTC-list and36
special INTC12 groups remain configured. Local LeakSanitizer is disabled for
the workspace; GitHub CI retains its normal sanitizer settings. The branch
Actions runs contain the actual independent CI status, complete logs, machine-
readable reports and Vita cross-build/package verification (application07.00).

The unchanged official PS2SDK Hello World now completes CreateSema and reaches
CreateThread (32) at001078e4 in InitThread after19451 instructions and24 handled
HLE calls, before main. The expected semaphore record is ID1/count0/max255/
initial0/option00121818. The qualifier additionally verifies the original ELF
string KernelTopThread at that address. Raw SetupThread stays11349 instructions;
independent reconstruction of original guest-copied SDK work RAM stays b962f3d4.
Exact timer/INTC, CP0 and registered-syscall state checks are retained. No SDK
IRQ has executed and no guest/PC/opcode patch is applied.

Tests exercise complete24-byte RAM preflight, MMIO exclusion, alias/boundary
access, untouched creation inputs, preserved status bytes, signed count limits,
all32 resource slots, stale IDs and slot reuse, count saturation/underflow,
explicit empty-Wait stops, negative interrupt-safe services in actual INTC
callbacks, syscall overrides, faults/context guards and resource ownership.
This semaphore implementation has no thread scheduler or wait queue; it does
not return success for a valid Wait that would need to block.

Contract, evidence and next work: [SEMAPHORES](../docs/SEMAPHORES.md).
The milestone publisher remains intentionally skipped; no new VPK is committed
to builds for manual device testing at this stage.
