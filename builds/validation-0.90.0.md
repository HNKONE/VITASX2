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

Physical Vita test: passed on 2026-11-14. The user supplied the actual device
log and photograph; see the accepted result below.

CI publication: source `f3e32d408818a78ec1b1fd23c87509eb0b2cd296`, [run 43569499294](https://github.com/HNKONE/VITASX2/actions/runs/43569499294). Both host profiles, compiled guest and Vita jobs passed. VPK SHA-256 `edf70e105306d342587559f46d20bbc11eeb35329d1e3974cacf75dcf8d5258f`, 1453707 bytes; guest SHA-256 `6791aa24adefe05fe84174e93719410fbf07dfc0c882e0e9ee21abe3c6716ffa`. ZIP CRC, SFO and bundled guest equality PASS. SDK image fingerprint `91d44a1226fa801cdd6364ac30ab8132b0e26a55194326543a2f45151d498142`, bundled SDK ELF SHA-256 `88bdae146c5606237f927d54418b0455ece4fecfde17598f52ad032c1d0fe2f5`. Generic SDK session, full framebuffer and Vita viewport agree across host profiles. Physical testing was pending at publication; the accepted result follows.

## Accepted physical result — 2026-11-14

The supplied log and photo show SDK LAB PASS, SDK DISPLAY PASS, the actual
Hello, World! text and block cursor. Device model 00010000, reported FW 3.74.
Instructions 113201, PC 001058b8, replies 5, uploads 94, DMA 189, qwords 2083.
VRAM hash b91cc705 matches the host reference. Circuit 2, source 640x224,
BP 0 / BW 10; viewport 960x336 at (0,112). Measured startup 3852924 us
(about 3.85 seconds); this is startup time, not game FPS.

Original log: device-test-0.90.0.log. SHA256
941a251125820929deb6646874ef4bc1d9f551edc3681f98875e0c5b6b61acab.
The separately supplied device photograph visually confirms the output; its
SHA256 is 43d083e05f18c0703a8b2875bac87817da3a7e18a1bef7568e8653e62f2730a6.
The photograph is not republished. The static nanosleep wait is the documented
0.90.0 behavior and is not a device failure. No new Vita test is required for
the optional host-only idle-clock work in 0.91.0.
