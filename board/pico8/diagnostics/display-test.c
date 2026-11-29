/* Hardware diagnostic: fbdev scanout, SDL/KMS, or GPi signal sweep. */
#define _POSIX_C_SOURCE 200809L
#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <stdint.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include "dpi-signals.h"

static int signal_sweep;
static volatile sig_atomic_t interrupted;
static void stop_test(int signum) { (void)signum; interrupted = 1; }

static const char *names[] = {"white", "red", "green", "blue", "checkerboard"};
static const uint8_t colours[][3] = {{255,255,255}, {255,0,0}, {0,255,0}, {0,0,255}};

static uint32_t channel(uint8_t value, struct fb_bitfield field)
{
    if (!field.length) return 0;
    return ((uint32_t)value * ((1u << field.length) - 1) / 255) << field.offset;
}

static int framebuffer(void)
{
    struct fb_fix_screeninfo fix;
    struct fb_var_screeninfo var;
    struct vt_stat vt;
    int fd = open("/dev/fb0", O_RDWR);
    if (fd < 0) { perror("open fb0"); return 1; }
    if (ioctl(fd, FBIOGET_FSCREENINFO, &fix) || ioctl(fd, FBIOGET_VSCREENINFO, &var)) {
        perror("framebuffer info"); close(fd); return 1;
    }
    printf("fb id=%.*s visible=%ux%u virtual=%ux%u offset=%u,%u bpp=%u stride=%u bytes=%u\n",
           16, fix.id, var.xres, var.yres, var.xres_virtual, var.yres_virtual,
           var.xoffset, var.yoffset, var.bits_per_pixel, fix.line_length, fix.smem_len);
    printf("fb channels r=%u/%u g=%u/%u b=%u/%u a=%u/%u\n",
           var.red.offset, var.red.length, var.green.offset, var.green.length,
           var.blue.offset, var.blue.length, var.transp.offset, var.transp.length);
    unsigned bytes = var.bits_per_pixel / 8;
    uint64_t right = ((uint64_t)var.xoffset + var.xres) * bytes;
    uint64_t end = ((uint64_t)var.yoffset + var.yres - 1) * fix.line_length + right;
    struct fb_bitfield fields[] = {var.red, var.green, var.blue, var.transp};
    int supported = fix.type == FB_TYPE_PACKED_PIXELS && fix.visual == FB_VISUAL_TRUECOLOR;
    for (unsigned i = 0; i < 4; i++) {
        if (fields[i].length > 8 || fields[i].offset + fields[i].length > var.bits_per_pixel ||
            fields[i].msb_right) supported = 0;
    }
    if (!supported || (var.bits_per_pixel != 16 && var.bits_per_pixel != 24 && var.bits_per_pixel != 32) ||
        !var.xres || !var.yres || right > fix.line_length || end > fix.smem_len) {
        fprintf(stderr, "Unsupported framebuffer layout; skipping safely\n"); close(fd); return 1;
    }
    uint8_t *pixels = mmap(NULL, fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (pixels == MAP_FAILED) { perror("mmap fb0"); close(fd); return 1; }
    int tty = open("/dev/tty1", O_RDWR);
    int old_mode = -1, old_vt = -1;
    if (tty >= 0) {
        if (!ioctl(tty, VT_GETSTATE, &vt)) old_vt = vt.v_active;
        if (ioctl(tty, VT_ACTIVATE, 1) || ioctl(tty, VT_WAITACTIVE, 1)) perror("activate tty1");
        if (!ioctl(tty, KDGETMODE, &old_mode) && ioctl(tty, KDSETMODE, KD_GRAPHICS)) perror("graphics tty1");
    } else perror("open tty1");
    if (ioctl(fd, FBIOBLANK, FB_BLANK_UNBLANK)) perror("unblank fb0");
    int rc = 0, memfd = -1;
    volatile uint32_t *dpi = NULL;
    uint32_t original = 0;
    if (signal_sweep) {
        memfd = open("/dev/mem", O_RDWR | O_SYNC);
        if (memfd < 0) { perror("open DPI registers"); rc = 1; goto cleanup; }
        void *mapping = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, DPI_PHYSICAL_ADDRESS);
        if (mapping == MAP_FAILED) { perror("map DPI registers"); rc = 1; goto cleanup; }
        dpi = mapping;
        original = dpi[0];
        printf("DPI id=0x%08x original=0x%08x\n", dpi[1], original);
        if (dpi[1] != DPI_EXPECTED_ID || original != DPI_EXPECTED_CONTROL) {
            fprintf(stderr, "Unexpected DPI hardware/state; no registers changed\n");
            munmap(mapping, 4096); dpi = NULL; rc = 1; goto cleanup;
        }
        signal(SIGTERM, stop_test);
        signal(SIGINT, stop_test);
    }
    unsigned count = signal_sweep ? 7 : 5;
    for (unsigned stage = 0; stage < count && !interrupted; stage++) {
        uint32_t requested = 0;
        if (signal_sweep) {
            requested = signal_control(original, stage);
            dpi[0] = requested;
            __sync_synchronize();
            printf("signals stage=%u name=%s requested=0x%08x readback=0x%08x duration=6s\n",
                   stage + 1, signal_names[stage], requested, dpi[0]);
            if (dpi[0] != requested) { rc = 1; break; }
        } else printf("fb pattern=%s duration=3s\n", names[stage]);
        for (unsigned y = 0; y < var.yres; y++) {
            uint8_t *row = pixels + (y + var.yoffset) * fix.line_length + var.xoffset * bytes;
            for (unsigned x = 0; x < var.xres; x++) {
                uint8_t r, g, b;
                if (signal_sweep) {
                    /* White top half, red/green/blue bars, checkerboard
                     * bottom quarter, and 1..7 black stripes identifying
                     * the stage even in a photo. */
                    int white = y < var.yres / 2 || ((x / 16 + y / 16) & 1);
                    if (y < 32 && x < (stage + 1) * 24 && x % 24 < 12) white = 0;
                    r = g = b = white ? 255 : 0;
                    if (y >= var.yres / 2 && y < var.yres * 3 / 4) {
                        unsigned bar = x * 3 / var.xres;
                        r = bar == 0 ? 255 : 0; g = bar == 1 ? 255 : 0; b = bar == 2 ? 255 : 0;
                    }
                } else if (stage == 4) r = g = b = ((x / 32 + y / 32) & 1) ? 255 : 0;
                else { r = colours[stage][0]; g = colours[stage][1]; b = colours[stage][2]; }
                uint32_t pixel = channel(r, var.red) | channel(g, var.green) |
                                 channel(b, var.blue) | channel(255, var.transp);
                memcpy(row + x * bytes, &pixel, bytes);
            }
        }
        /* Readback confirms the mapping was written, not that the LCD shows it. */
        uint32_t sample = 0;
        memcpy(&sample, pixels + var.yoffset * fix.line_length + var.xoffset * bytes, bytes);
        printf("fb first-pixel=0x%08x\n", sample);
        sleep(signal_sweep ? 6 : 3);
        if (signal_sweep && dpi[0] != requested) {
            fprintf(stderr, "DPI control changed during stage: 0x%08x; stopping\n", dpi[0]);
            rc = 1; break;
        }
    }
cleanup:
    if (dpi) {
        dpi[0] = original;
        __sync_synchronize();
        printf("signals restored=0x%08x\n", dpi[0]);
        if (dpi[0] != original) rc = 1;
        munmap((void *)dpi, 4096);
    }
    if (memfd >= 0) close(memfd);
    munmap(pixels, fix.smem_len);
    close(fd);
    if (tty >= 0) {
        if (old_mode >= 0) ioctl(tty, KDSETMODE, old_mode);
        if (old_vt > 0) ioctl(tty, VT_ACTIVATE, old_vt);
        close(tty);
    }
    return interrupted ? 1 : rc;
}

static int sdl(void)
{
    if (SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL init: %s\n", SDL_GetError()); return 1; }
    SDL_Window *window = SDL_CreateWindow("Display diagnostic", 0, 0, 240, 320, SDL_WINDOW_FULLSCREEN);
    SDL_Renderer *renderer = window ? SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED) : NULL;
    if (!renderer) {
        fprintf(stderr, "SDL window/renderer: %s\n", SDL_GetError());
        if (window) SDL_DestroyWindow(window);
        SDL_Quit(); return 1;
    }
    SDL_RendererInfo info;
    int w, h, rc = 0;
    SDL_GetRendererInfo(renderer, &info);
    if (SDL_GetRendererOutputSize(renderer, &w, &h)) {
        fprintf(stderr, "SDL output size: %s\n", SDL_GetError()); rc = 1; goto done;
    }
    printf("SDL driver=%s renderer=%s size=%dx%d\n", SDL_GetCurrentVideoDriver(), info.name, w, h);
    SDL_ShowCursor(SDL_DISABLE);
    for (unsigned stage = 0; stage < 5; stage++) {
        printf("SDL pattern=%s duration=3s\n", names[stage]);
        Uint32 start = SDL_GetTicks();
        do {
            SDL_PumpEvents();
            uint8_t r = stage < 4 ? colours[stage][0] : 0;
            uint8_t g = stage < 4 ? colours[stage][1] : 0;
            uint8_t b = stage < 4 ? colours[stage][2] : 0;
            if (SDL_SetRenderDrawColor(renderer, r, g, b, 255) || SDL_RenderClear(renderer)) {
                fprintf(stderr, "SDL clear: %s\n", SDL_GetError()); rc = 1; goto done;
            }
            if (stage == 4) {
                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                for (int y = 0; y < h; y += 32) for (int x = 0; x < w; x += 32) {
                    if ((x / 32 + y / 32) & 1) {
                        SDL_Rect rect = {x, y, 32, 32};
                        if (SDL_RenderFillRect(renderer, &rect)) {
                            fprintf(stderr, "SDL checker: %s\n", SDL_GetError()); rc = 1; goto done;
                        }
                    }
                }
            }
            SDL_RenderPresent(renderer);
            SDL_Delay(16);
        } while (SDL_GetTicks() - start < 3000);
    }
done:
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return rc;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    if (argc != 2) { fprintf(stderr, "Usage: display-test fb|sdl|signals\n"); return 2; }
    if (!strcmp(argv[1], "signals")) {
        /* Physical MMIO address is specific to BCM2837. Refuse other Pis. */
        char model[128] = {0};
        FILE *file = fopen("/proc/device-tree/model", "rb");
        if (file) { fread(model, 1, sizeof(model) - 1, file); fclose(file); }
        if (!strstr(model, "Raspberry Pi Zero 2 W")) {
            fprintf(stderr, "Signal sweep requires a Raspberry Pi Zero 2 W\n"); return 1;
        }
        signal_sweep = 1;
        return framebuffer();
    }
    if (!strcmp(argv[1], "fb")) return framebuffer();
    if (!strcmp(argv[1], "sdl")) return sdl();
    fprintf(stderr, "Unknown test: %s\n", argv[1]);
    return 2;
}
