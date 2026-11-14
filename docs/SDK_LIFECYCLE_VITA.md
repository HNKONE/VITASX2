# Complete SDK lifecycle on Vita — 0.94.0

The Vita demo now explicitly selects the three host-qualified policies:
idle timer events, raw indexed TLB descriptor storage and root KExit.
The original bundled Hello World is unchanged. Its two sleeps execute,
the screen clears, Hello Again, World! appears at the original cursor
position, TerminateLibrary restores 48 descriptors and KExit(0) ends the
owned lab process. The last framebuffer remains available to the presenter.

## Execution and bounds

SdkSession drives real SIF queues and the decoded empty-ROM IOP peer.
Vita runs 2048 step attempts per slice, polls SELECT and yields to the OS.
A total cap of 4,000,000 attempts leaves headroom over the measured complete
2614043 guest instructions. Guest sleep time advances at supported idle
timer events; five and ten guest seconds are not real-time device waits.
No instruction address, status code, framebuffer or syscall result is
patched to force progress. Fixture constants are used only for the verdict.

The terminal observer requires genuine Exited, completion with code zero,
zero CP0 exception events, two timer wakes, 48 descriptor writes, five IOP
replies, 3394 uploads and full-VRAM hash a0a1acbc. The exit record preserves
PC 001078d4. The log also records resource retirement and virtual cycles.
Nonzero exit, cancellation, errors or exhausted budget produce FAIL rather
than accepting a partially drawn frame. No more guest/device work is done
after Exited; repeating the demo loads a fresh process.

## Display and automated evidence

The existing generic DISPFB/DISPLAY decoder and portable presenter render
the final 640x224 circuit into the 960x336 viewport at (0,112). Result text
stays above the viewport and controls below it. Both the early display-only
profile and its historical evidence remain separate regression checks.

The new 16-check lifecycle suite uses the same policies, slice and cap as
Vita. It tests cancellation followed by reload, two complete independent
runs, resource retirement, full-memory equality, every output pixel,
padded pitch/letterbox canaries, stable terminal runs and detached state.
The full qualifier independently rebuilds all 4 MiB from original SDK font
bytes and compares both source display and scaled viewport. Publication
requires that evidence plus Debug/Release byte equality and all 111 CTests
in each profile. New artifacts are named sdk-lifecycle*; the published
assets/sdk-0.94.0.png contains the final second-message viewport.

## Device check

Install builds/VITASX2-0.94.0.vpk and launch. Expect SDK LAB PASS,
SDK DISPLAY PASS and the original white Hello Again, World! with cursor
on black. Send a photo and ux0:data/VITASX2/test-0.94.0.log.
R+LEFT repeats the SDK; LEFT runs the earlier compiled color fixture;
START exits; SELECT cancels while running. CROSS diagnostics are optional.

Physical verification was accepted on 2026-11-14: the supplied log and photo
confirm the final message, exit, wake/table counts and matching full-VRAM hash.
See [recorded evidence](../builds/validation-0.94.0.md). This stage combines the already qualified
[idle clock](EE_IDLE_CLOCK.md), [descriptor bank](TLB_DESCRIPTORS.md),
[process exit](PROCESS_EXIT.md) and [display](SDK_VITA.md) paths on ARM.
Their pinned PS2SDK and PCSX2 primary references remain applicable.
This is an empty-ROM/HLE lab: descriptor storage does not translate memory,
process exit does not boot OSDSYS and BIOS/game compatibility is unestablished.
