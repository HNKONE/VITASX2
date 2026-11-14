# VITASX2 0.90.0 device candidate

This milestone runs the bundled unchanged PS2SDK Hello World at startup and
presents its actual shared-memory framebuffer on Vita. No BIOS or external
file is required. Earlier raw ELF and compiled 64x64 paths remain available.

Local Release and Debug ASan/UBSan: 104/104 CTests, no failures or skips.
Presenter: 8/8 groups. Shared production SDK session: 19/19 checks, including
full-memory/budget equivalence and exact comparison with the independent
MSX-font frame. Both 640x224 captures and 960x544 preview surfaces agree.
All 182 canonical earlier SDK reports pass and match across host profiles.

Expected startup: SDK LAB PASS, white Hello, World! plus block cursor on black,
then SDK DISPLAY PASS. The guest is genuinely parked in nanosleep; the image
is static. Test R+LEFT to repeat, optionally LEFT for the earlier colored
compiled fixture. Send a screenshot/photo and
ux0:data/VITASX2/test-0.90.0.log. CROSS diagnostics are optional.

The host preview is assets/sdk-0.90.0.png; it verifies framebuffer placement
and scaling, and is not a device screenshot. See docs/SDK_VITA.md for exact
scope, primary source references and source/program fingerprints.

Physical Vita test: pending. CI will append exact source and package receipts
only after its real build, validation and normal Git publication succeed.
