# 0.94.0 SDK lifecycle milestone

The bundled, unchanged PS2SDK Hello World runs through both sleeps, original
second message, all 48 TLB descriptor writes and genuine root KExit(0).
The Vita demo uses the same explicit policies and 2048-attempt chunks as the
new host lifecycle test; SELECT cancels and a 4,000,000-attempt cap bounds it.

Local Release: 111/111 CTests PASS, including 16/16 lifecycle checks.
Debug ASan/UBSan and full qualification are required again by CI before
publication. The workflow appends its exact successful source/run/package
receipt below only when all required jobs finish successfully.

Expected final evidence: 2614043 instructions, exit PC 001078d4, code 0,
zero CP0 exception events, two timer wakes, 48 indexed TLB writes, 3394
uploads, five IOP replies, final VRAM a0a1acbc. Two threads, ten semaphores
and fourteen callbacks retire. The guest source, executable and font are
unchanged. No PC patches or synthetic timer semaphore wakeups are added.

Publication compares all 4 MiB with independent original-font reconstruction,
compares each final viewport pixel with independent scaling, and requires
byte equality across Debug and Release. Package checks include ZIP CRC,
SFO 09.40, exact compiled guest/SDK ELF, original SDK sources and licenses.
The verified VPK is committed through normal Git, never Base64 through API.

Physical Vita test: pending. Install VITASX2-0.94.0.vpk and launch. Expected:
SDK LAB PASS, SDK DISPLAY PASS and original Hello Again, World! plus cursor.
Send one photo and ux0:data/VITASX2/test-0.94.0.log. R+LEFT can check replay;
CROSS full diagnostics are optional. This is an HLE/empty-ROM lab, with
virtual sleep advances and descriptor storage; BIOS and games are unsupported.

CI publication: source `3f1dd0ffaacf3d9d85428556a1083bb4fa2c2ada`, [run 43597188227](https://github.com/HNKONE/VITASX2/actions/runs/43597188227). Both host profiles, compiled guest and Vita jobs passed. VPK SHA-256 `be437acb39ef25ebbfead4a8026cd50bc1ac1f15fab55c7da841864fc4bdd98a`, 1460127 bytes; guest SHA-256 `6791aa24adefe05fe84174e93719410fbf07dfc0c882e0e9ee21abe3c6716ffa`. ZIP CRC, SFO and bundled guest equality PASS. SDK image fingerprint `91d44a1226fa801cdd6364ac30ab8132b0e26a55194326543a2f45151d498142`, bundled SDK ELF SHA-256 `88bdae146c5606237f927d54418b0455ece4fecfde17598f52ad032c1d0fe2f5`. Complete SDK lifecycle, independently reconstructed full VRAM and final Vita viewport agree across host profiles. Physical testing remains pending.
