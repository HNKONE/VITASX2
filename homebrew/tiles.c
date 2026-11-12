/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Freestanding EE graphics fixture; no libc, kernel, SDK or host callbacks.
 * Uses the current 64x64 GS profile. BREAK is a diagnostic end marker.
 * This is not a general PS2SDK program or a console video initialization demo.
 */
typedef unsigned int u32;
static u32 packet[64][4] __attribute__((aligned(16)));
volatile u32 progress[4] __attribute__((section(".progress")));
static unsigned used;
#define MMIO(address) (*(volatile u32 *)(address))

static void begin(void) { used = 1; }
static void ad(u32 low, u32 high, u32 reg) {
    volatile u32 *q = (volatile u32 *)((u32)&packet[used++] | 0xa0000000u);
    q[0] = low; q[1] = high; q[2] = reg; q[3] = 0;
}
static void vertex(unsigned x, unsigned y, u32 z) {
    ad((x << 4) | (y << 20), z, 5);
}
static void submit(void) {
    volatile u32 *q = (volatile u32 *)((u32)&packet[0] | 0xa0000000u);
    q[0] = 0x8000u | (used - 1); q[1] = 0x10000000u;
    q[2] = 0x0e; q[3] = 0; /* PACKED A+D, NREG1, EOP */
    MMIO(0x1000a010u) = (u32)packet; /* physical MADR */
    MMIO(0x1000a020u) = used;
    MMIO(0x1000a000u) = 0x101;      /* normal RAM -> GIF */
    while (MMIO(0x1000a000u) & 0x100) { }
}
int main(void) {
    MMIO(0x1000e000u) = 1;
    begin();
    ad(0x10000, 0, 0x4c);  /* FBP0/BW1, PSMCT32 */
    ad(63u << 16, 63u << 16, 0x40);
    ad(0x30000, 0, 0x47); ad(2, 0, 0x4e); ad(6, 0, 0);
    submit();
    for (unsigned frame = 0; frame < 3; ++frame) {
        for (unsigned row = 0; row < 8; ++row) {
            begin();
            for (unsigned col = 0; col < 8; ++col) {
                const u32 red = 16 + col * 29 + frame * 7;
                const u32 green = 16 + row * 29 + frame * 5;
                const u32 blue = ((row ^ col ^ frame) & 1) ? 224 : 32;
                ad(0x80000000u | red | (green << 8) | (blue << 16), 0x3f800000, 1);
                vertex(col * 8, row * 8, frame + 1);
                vertex((col + 1) * 8, (row + 1) * 8, frame + 1);
            }
            submit();
            ++progress[2];
        }
        progress[1] = frame + 1;
    }
    begin(); ad(0, 0, 0); ad(0xffe0f050u, 0x3f800000, 1);
    vertex(60, 60, 0xffffffffu); submit();
    progress[0] = 0x48423633; /* HB63 */
    return 0;
}
