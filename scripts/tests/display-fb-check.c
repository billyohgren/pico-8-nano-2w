/* Host test of actual framebuffer drawing with wrapped device calls.
 * Compile with SDL2 headers, -ffunction-sections -fdata-sections,
 * -Wl,--gc-sections and --wrap for open,close,ioctl,mmap,munmap,sleep.
 * SDL code is discarded; no display or SDL runtime is needed. */
#include <SDL.h>
#include <assert.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "../../board/pico8/diagnostics/dpi-signals.h"
static struct fb_fix_screeninfo fixture_fix;
static struct fb_var_screeninfo fixture_var;
static unsigned char *memory;
static unsigned pattern;
static int fixture_signals;
static uint32_t registers[1024];
int __wrap_open(const char *path, int flags, ...) {
    (void)flags;
    if (!strcmp(path, "/dev/fb0")) return 100;
    if (!strcmp(path, "/dev/tty1")) return 101;
    if (!strcmp(path, "/dev/mem")) return 102;
    abort();
}
int __wrap_close(int fd) { assert(fd>=100 && fd<=102); return 0; }
int __wrap_ioctl(int fd, unsigned long request, ...) {
    assert(fd==100 || fd==101);
    if (request==FBIOBLANK || request==VT_ACTIVATE || request==VT_WAITACTIVE || request==KDSETMODE) return 0;
    va_list ap; va_start(ap, request); void *arg=va_arg(ap, void*); va_end(ap);
    if (request==FBIOGET_FSCREENINFO) memcpy(arg, &fixture_fix, sizeof fixture_fix);
    else if (request==FBIOGET_VSCREENINFO) memcpy(arg, &fixture_var, sizeof fixture_var);
    else if (request==KDGETMODE) *(int*)arg=KD_TEXT;
    else if (request==VT_GETSTATE) ((struct vt_stat*)arg)->v_active=3;
    else abort();
    return 0;
}
void *__wrap_mmap(void *addr, size_t size, int prot, int flags, int fd, off_t offset) {
    (void)addr; (void)prot; (void)flags;
    if (fd==102) { assert(size==4096 && offset==DPI_PHYSICAL_ADDRESS); return registers; }
    assert(fd==100 && offset==0);
    memory=malloc(size); memset(memory, 0xa5, size); return memory;
}
int __wrap_munmap(void *addr, size_t size) {
    if (addr==registers) { assert(size==4096); return 0; }
    assert(addr==memory); free(addr); return 0;
}
unsigned __wrap_sleep(unsigned seconds) {
    assert(seconds==(fixture_signals?6:3) && pattern<(fixture_signals?7u:5u));
    if (fixture_signals) {
        static const uint32_t expected[]={0x12801,0x12803,0x12805,0x2801,0x2807,0x12c01,0x2c07};
        assert(registers[0]==expected[pattern]);
        assert(((registers[0]^DPI_EXPECTED_CONTROL) & ~(DPI_DE_MODE|DPI_CLOCK_INVERT|DPI_DE_DISABLE|DPI_VSYNC_DISABLE))==0);
    }
    static const uint32_t rgb32[]={0xffffffff,0xffff0000,0xff00ff00,0xff0000ff};
    static const uint32_t rgb16[]={0xffff,0xf800,0x07e0,0x001f};
    unsigned bytes=fixture_var.bits_per_pixel/8;
    for (unsigned pos=0; pos<fixture_fix.smem_len; pos++) {
        unsigned y=pos/fixture_fix.line_length;
        unsigned col=pos%fixture_fix.line_length;
        unsigned start=fixture_var.xoffset*bytes;
        unsigned char expected=0xa5;
        if (y>=fixture_var.yoffset && y<fixture_var.yoffset+fixture_var.yres &&
            col>=start && col<start+fixture_var.xres*bytes) {
            unsigned x=(col-start)/bytes;
            uint32_t value;
            if (fixture_signals) {
                unsigned py=y-fixture_var.yoffset;
                int white=py<fixture_var.yres/2 || ((x/16+py/16)&1);
                if (py<32 && x<(pattern+1)*24 && x%24<12) white=0;
                value=bytes==4?(white?0xffffffff:0xff000000):(white?0xffff:0);
            } else if (pattern<4) value=bytes==4?rgb32[pattern]:rgb16[pattern];
            else {
                int white=((x/32+(y-fixture_var.yoffset)/32)&1);
                value=bytes==4?(white?0xffffffff:0xff000000):(white?0xffff:0);
            }
            expected=(value>>(8*((col-start)%bytes)))&255;
        }
        assert(memory[pos]==expected);
    }
    pattern++; return 0;
}
#define main diagnostic_main
#include "../../board/pico8/diagnostics/display-test.c"
#undef main
int main(void) {
    for (int bits=16; bits<=32; bits+=16) {
        memset(&fixture_var,0,sizeof fixture_var);
        fixture_var.xres=65; fixture_var.yres=66; fixture_var.xoffset=3; fixture_var.yoffset=2;
        fixture_var.xres_virtual=70; fixture_var.yres_virtual=70; fixture_var.bits_per_pixel=bits;
        fixture_var.red=(struct fb_bitfield){bits==32?16:11,bits==32?8:5,0};
        fixture_var.green=(struct fb_bitfield){bits==32?8:5,bits==32?8:6,0};
        fixture_var.blue=(struct fb_bitfield){0,bits==32?8:5,0};
        fixture_var.transp=(struct fb_bitfield){bits==32?24:0,bits==32?8:0,0};
        fixture_fix.type=FB_TYPE_PACKED_PIXELS; fixture_fix.visual=FB_VISUAL_TRUECOLOR;
        fixture_fix.line_length=70*(bits/8)+8; fixture_fix.smem_len=fixture_fix.line_length*70;
        pattern=0; assert(framebuffer()==0); assert(pattern==5);
        fixture_signals=signal_sweep=1;
        registers[0]=DPI_EXPECTED_CONTROL; registers[1]=DPI_EXPECTED_ID;
        pattern=0; assert(framebuffer()==0); assert(pattern==7);
        assert(registers[0]==DPI_EXPECTED_CONTROL);
        registers[0]=0x12800; pattern=0; assert(framebuffer()==1); assert(pattern==0);
        assert(registers[0]==0x12800); /* Unexpected state must not be changed. */
        registers[0]=DPI_EXPECTED_CONTROL; registers[1]=0;
        pattern=0; assert(framebuffer()==1); assert(pattern==0);
        assert(registers[0]==DPI_EXPECTED_CONTROL); /* Wrong hardware rejected. */
        fixture_signals=signal_sweep=0;
        fixture_fix.smem_len=1; pattern=0; assert(framebuffer()==1); assert(pattern==0);
    }
    puts("PASS: RGB565/ARGB8888 patterns, padding, offsets, bounds; seven signal presets, register restoration, wrong hardware/state rejection");
}
