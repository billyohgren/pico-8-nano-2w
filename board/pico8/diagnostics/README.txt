GPi Case 1 / Pi Zero 2 W - display diagnostic v4

The last video was from the v2 sweep (v3 never ran on the card). It showed:
- with VSYNC disabled, the test picture was clean but rolled sideways;
- with VSYNC on, as today, the picture is garbage;
- with DE disabled, the screen was black.
So pixels, clock, HSYNC and DE work, and vertical sync is the suspect.
v4 tries sync polarities in one boot. It changes one DPI register per stage
and restores it before PICO-8 starts. A reboot also resets it.

INSTALL
1. Keep backups of your current rootfs.cpio.gz and gpicase.txt.
2. Copy BOTH rootfs.cpio.gz and gpicase.txt from this zip onto the SD card,
   replacing those two files. Keep config.txt and the pico-8 folder.
3. If display-test.disabled exists on the card, delete it.
4. Eject, boot, and film the screen continuously from power-on for 90 s.

WHAT TO WATCH FOR
Seven stages, six seconds each, starting about 15 s after power-on. Each
shows the same test picture, probably sideways:
  white half, three colour bars (red, green, blue), checkerboard quarter,
  and 1-7 short black stripes at one edge. Count the stripes = stage.

  1 stripe:  current settings (expected: garbage)
  2 stripes: VSYNC inverted
  3 stripes: HSYNC inverted
  4 stripes: both syncs inverted
  5 stripes: VSYNC + data-enable inverted
  6 stripes: VSYNC + pixel clock inverted
  7 stripes: VSYNC disabled (expected: clean but rolling, like last time)

For each stage, note: is the picture STILL (not rolling or jumping), are
the squares sharp, and what order do the colour bars appear in?
After the sweep PICO-8 starts with the current settings, so its screen is
expected to stay garbled or black in this test.

SEND BACK
- The video.
- From the card, after the 90 s: display-test.log, display-report.txt,
  pico8-launch.log.

UNDO
Restore BOTH backed-up files: rootfs.cpio.gz and gpicase.txt.
