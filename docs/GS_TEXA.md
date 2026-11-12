# Selected PSMCT24 and TEXA reads in 0.59.0

TEX0_1 now accepts PSM=0 (PSMCT32) or1 (PSMCT24), retaining the fixed
BP128/BW1 slot and logical dimensions1..64. PSMCT24 reads the same stored
word and ignores its high byte. No swizzled/shared GS memory is added.

TEXA (A+D address0x3b) retains TA0 bits0..7,AEM bit15 and TA1 bits32..39.
Other bits reject atomically. Reset TEXA is zero; reset TEX0 remains32-bit.
For a24-bit fetch, RGB remains unchanged and alpha is:

| Input | Expanded alpha |
| --- | --- |
| AEM=0 | TA0 |
| AEM=1,RGB nonzero | TA0 |
| AEM=1,RGB zero | 0 |
| PSMCT32 | Original stored alpha, independent of TEXA |

TA1 is visible raw state but unused by these two formats. PSMCT16 is not
selected. AEM classifies the addressed RGB,ignoring the stored alpha byte.
Each neighbor expands before bilinear interpolation. Applying AEM after
filtering would produce different alpha at black/color boundaries and is
explicitly tested. TFX/TCC,fog,alpha/depth tests,PABE,FBA and FRAME masking
consume the existing downstream results. TCC=0 still selects vertex alpha.

IMAGE and local copies retain their PSMCT32 profiles and raw bytes.
There is no packed24-bit IMAGE upload or24-bit local-copy format. Switching
TEX0/TEXA never converts storage,including during an active IMAGE transfer.
Local32-bit copies preserve ignored high bytes for a later32-bit view.
No new core arrays,cursors or counters are introduced. TEXA/TEX0 changes
retain pending UV/vertices. CPU reset retains state; GS reset restores
defaults. Whole normal/nested DMA staging includes these register effects.

## Original guest and independent reference

An original16x16 tile alternates black and colored4x4 cells,with stored
alpha32 on its left half and192 on its right. PSMCT32 IMAGE supplies the
raw256 words. Six blended16x20 panels sample it over a fixed background:

| Column | Upper row | Lower row |
| --- | --- | --- |
| Left | PSMCT32,nearest | PSMCT32,bilinear; TEXA ignored |
| Middle | PSMCT24,TA0=64,nearest,AEM=0 | PSMCT24,TA0=64,bilinear,AEM=1 |
| Right | PSMCT24,TA0=128,nearest,AEM=0 | PSMCT24,TA0=128,bilinear,AEM=1 |

The cyan point marks completion. Independent reference equations compute
each raw tile word,per-neighbor expansion,filter weights and blend over
the background. The verifier checks all12288 surface words,every GS
register,parser/counters and selected CPU/DMA completion state. It also
detects damage to ignored stored alpha or unused TA1,not merely colors.

18 EE instructions;7 DMA tags/138 quadwords,peak CALL depth2,empty stack.
Five GIF tags/one EOP,70 values (67 A+D/three REGLIST),15 vertices,
8 primitives,6017 color/Z writes,1920 samples and blends. IMAGE has64
payloads/256 texels/one upload; no local copies.

| Surface | FNV-1a checksum |
| --- | --- |
| Color | 351c5d0f |
| Depth | 40b429a1 |
| Raw texture | 991b3165 |

![Native reference](../assets/gif-texa-0.59.0.png)

26 new groups bring GIF to687. Coverage includes every TA0 and stored
alpha byte,AEM,all single RGB bits,TA1 retention,all64 PSM codes,all256
bilinear weight pairs,all TFX/TCC combinations,addressing,ATST boundaries,
PABE/FBA ordering,DATE/Z,pending UV,all geometry/both filters,live IMAGE,
raw local copies,reset,normal/nested rollback,budgets and prior exact scene.

Host: `--gif-texa-smoke`, `--gif-texa-ppm FILE`, `--gif-texa-selftest`.
Vita: startup tests,CIRCLE,TRIANGLE,L,DOWN,LEFT; return
`ux0:data/VITASX2/test-0.59.0.log` and a photo. Physical execution remains
pending. This is a64x64 diagnostic GS lab without BIOS/game boot.
