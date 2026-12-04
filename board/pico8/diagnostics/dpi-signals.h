#ifndef GPICASE_DPI_SIGNALS_H
#define GPICASE_DPI_SIGNALS_H
/* Register bits from vc4_dpi.c (raspberrypi/linux rpi-6.12.y, DPI_C).
 * Diagnostic only: never disable DPI, change RGB mapping or alter timings.
 *
 * v2 found: VSYNC disabled gives a clean but rolling picture; VSYNC enabled
 * gives garbage; DE disabled gives black. v4 sweeps sync polarity.
 */
#define DPI_PHYSICAL_ADDRESS 0x3f208000
#define DPI_EXPECTED_ID 0x00647069u
#define DPI_EXPECTED_CONTROL 0x00012801u
#define DPI_CLOCK_INVERT (1u << 10)
#define DPI_HSYNC_INVERT (1u << 9)
#define DPI_VSYNC_INVERT (1u << 8)
#define DPI_DE_INVERT (1u << 7)
#define DPI_VSYNC_DISABLE (1u << 2)

static const char *signal_names[] = {
    "baseline", "VSYNC-inverted", "HSYNC-inverted", "both-syncs-inverted",
    "VSYNC-and-DE-inverted", "VSYNC-and-clock-inverted", "VSYNC-disabled"
};

static uint32_t signal_control(uint32_t original, unsigned stage)
{
    switch (stage) {
    case 1: return original | DPI_VSYNC_INVERT;
    case 2: return original | DPI_HSYNC_INVERT;
    case 3: return original | DPI_HSYNC_INVERT | DPI_VSYNC_INVERT;
    case 4: return original | DPI_VSYNC_INVERT | DPI_DE_INVERT;
    case 5: return original | DPI_VSYNC_INVERT | DPI_CLOCK_INVERT;
    case 6: return original | DPI_VSYNC_DISABLE; /* v2 reference: clean, rolling */
    default: return original;
    }
}
#endif
