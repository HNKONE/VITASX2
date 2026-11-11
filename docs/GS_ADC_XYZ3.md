# Selected ADC/XYZ3 draw suppression in 0.39.0

The fixed 64x64 GS lab accepts a suppress-drawing kick while still consuming
its vertex, matching the selected PCSX2 vertex-assembly behavior. No upstream
renderer function is imported and existing integer raster rules are retained.

| Wire path | Suppression selection | Coordinate payload |
| --- | --- | --- |
| PACKED XYZ2, descriptor 5 | ADC bit 111 = high half bit 47 | X/Y in separate 32-bit lanes |
| PACKED XYZ3, descriptor d | Always, regardless of ADC | Same lanes as packed XYZ2 |
| PACKED A+D, address d | Always | Raw 64-bit XYZ |
| REGLIST, descriptor d | Always | Raw 64-bit XYZ |

Only integer XY and zero Z are supported. Other packed padding bits and all
unsupported fields still reject, even if the primitive would not draw. ADC
is a packed bit, not a raw 64-bit register flag. Raw bit 47 belongs to Z and
therefore still rejects. XYZF/FOG, textures, depth, blending, subpixel raster,
VRAM/scanout and game boot remain outside this profile.

## Vertex and counter semantics

All forms update the same canonical coordinate latch exposed at registers()[5].
Register d is an input alias and does not have its own persistent latch in
this diagnostic model. The skip flag is never stored in the latch or vertices.
RGBA is captured normally when XYZ is consumed; Q remains unused.

- A point completes on every kick, so a suppressed point writes no pixel.
- A sprite completes on the second vertex and consumes the pair.
- A triangle list completes on the third vertex and consumes the triple.
- A strip completes on each vertex after the first two, then retains the
  latest edge, including the skipped vertex and its color.
- A fan also completes after two vertices and retains its hub/latest rim.

Suppression on an incomplete prefix does not suppress a future completion.
A suppressed completion advances assembly even if its area is zero or its
coordinates lie outside the target. It performs no raster loops/pixel writes.
The next ordinary XYZ2 kick can draw using the retained vertices/colors.

primitives() continues to count all assembled primitives, including explicit
skips and degenerates. skipped_primitives() counts only completed primitives
explicitly suppressed by ADC/XYZ3; it is not a count of rejected vertices,
incomplete prefixes, degenerate or clipped triangles. The counter is part of
the copied device state. PRIM/PRE restart assembly but retain cumulative
history. CPU reset retains the attached device; explicit GS reset clears it.

## Transaction policy

Validate packed XY/high fields before touching registers/cache/counters.
REGLIST preflights both raw values before applying either, including a
suppressed first/second XYZ. Rejected quadwords retain parser position and
prior state for retry. Whole-request DMA staging copies the shared vertices,
their colors and skip count along with pixels/registers; a late error commits
none of that request. Previously committed skipped history remains available.

## Guest and independent image

LEFT executes an original 18-instruction EE guest with the existing nested
CALL/RET DMA path: seven DMAtags, 39 data quadwords, peak stack depth 2,
final ASP=ASR0=ASR1=0. Final CHCR=70000005, MADR=00101540, TADR=00101500,
QWC=0, STAT=4. GIF consumes eight tags/one EOP and 32 values: 12 AD, 16
direct PACKED and four REGLIST. There are 13 vertices and ten assembled
primitives, of which four are suppressed.

One IIP strip has vertices (6,6), (6,24), (58,6), (58,24), (10,34), (10,58),
(54,34), (54,58). Vertex 4 has packed XYZ2 ADC=1; vertex 5 uses packed XYZ3.
These suppress the two connecting triangles while retaining the edge for
the second panel. Two additional points at (32,28)/(32,30) are suppressed
through A+D/REGLIST XYZ3. The final visible marker at (58,60) uses XYZ2.

Vertex RGBA is R=4x, G=4y, B=240-2x, A=255. Each covered pixel in the two
rectangles x=[6,58), y=[6,24) and x=[10,54), y=[34,58) independently expects
R=4x+2, G=4y+2, B=239-2x, A=255. The oracle evaluates these direct formulas
without renderer edge/barycentric helpers. Other pixels remain ff282018,
except the marker ffe0f050. All 4096 words are checked, not only the FNV-1a
checksum fde0f58d. 4096 background + 936 top + 1056 bottom + 1 marker =
6089 writes. Both bridge triangles and both gap points write zero pixels.

Host options: --gif-adc-smoke and --gif-adc-ppm FILE. The native PNG is
exported from the actual host target. Prior graphics probes are retained.

## Validation

24 groups bring GIF to 152; EE=370, IOP=168, SIF=64 and DMA=56 are unchanged.
49 CTest cases pass under host ASan/UBSan. Locally leak detection is disabled
because the execution environment uses ptrace; CI's sanitizer defaults remain.
Tests cover every supported skip wire path, prefix/completion rules, sprite
and list consumption, strip/fan cached positions and RGBA, an independent
gradient half-plane, analytic disconnected panels, all reserved packed XYZ
bits, raw-field restrictions, EOP/PRIM/PRE/reset lifecycle, REGLIST/DMA
rollback/retry, guest SQ in a delay slot, nested failure, zero/stopped work,
step/budgets 1..20 and deliberate verifier failures.

The pinned VitaSDK builds package 03.90/HNKVITA02. Physical execution of
0.39.0 is confirmed by the supplied log/photo: all groups pass, skip=4,
6089 writes/fde0f58d, separate gradient panels. The new 0.40.0 line path
still needs physical testing; see GS_LINES.md.
