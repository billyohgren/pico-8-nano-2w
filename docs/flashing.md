# Putting the image on a card

## What you need

- A microSD card (any size — the image is under 100 MB)
- Your own `pico-8_<version>_raspi.zip` from your Lexaloffle account
- A Raspberry Pi Zero 2 W, HDMI cable and a USB keyboard
- **Strongly recommended for the first boot:** a USB-to-serial adapter on
  GPIO 14/15. See "If nothing appears" below — there is no console on this
  image, so serial is the only way to see what went wrong.

## 1. Build and export the image

```sh
./scripts/br build
./scripts/br image        # -> output/sdcard.img
```

The build needs nothing from Lexaloffle. PICO-8 is not in the image.

## 2. Write it to the card

Easiest is Raspberry Pi Imager: choose "Use custom", pick
`output/sdcard.img`, select your card, write.

From the terminal on macOS:

```sh
diskutil list                                    # find your card, e.g. /dev/disk4
diskutil unmountDisk /dev/disk4
sudo dd if=output/sdcard.img of=/dev/rdisk4 bs=4m
diskutil eject /dev/disk4
```

**Preferred (PicoPi-style):** format the card as one FAT32 volume of any size
and unzip `output/pico8-fat-files.zip` onto it. A 32 GB card stays 32 GB.
`sdcard.img` is a 256 MB Imager convenience image, not a size cap.

Two macOS details for `dd`: use `/dev/rdisk4` rather than `/dev/disk4` — the
raw device is far faster — and press **Ctrl-T** for progress, because BSD `dd`
has no `status=progress`. Check the disk number carefully; `dd` to the wrong
one destroys it.

## 3. Add PICO-8

Take the card out and plug it back in. A volume called **PICO8BOOT** appears.

Open your `pico-8_<version>_raspi.zip` and copy the whole **`pico-8` folder**
onto PICO8BOOT, so you end up with:

```
PICO8BOOT/
├── pico-8/           <- the folder you just copied
│   ├── pico8_dyn
│   ├── pico8.dat
│   └── ...
├── config.txt
├── pico8.txt
├── rootfs.cpio.gz    <- the OS (ramdisk)
├── wifi.txt
├── zImage
└── ...
```

Any PICO-8 version works. Nothing is pinned: the launcher looks for
`pico8_dyn` by name, so upgrading later means replacing this folder.

It must be `pico8_dyn`, the dynamically linked build — it uses the SDL2 in the
image, which is built with the KMSDRM backend. `pico8_64` is 64-bit and will
not run here; the launcher will tell you so if that is all it finds.

## 4. Wi-Fi

Edit `wifi.txt` on the same PICO8BOOT volume:

```
ssid=MyNetwork
psk=mypassword
country=SE
```

`country=` is required — the radio will not transmit without knowing which
channels are legal where you are.

`country=` is required. Without a regulatory domain the radio does not know
which channels are legal where you are, and will not transmit.

This is read on every boot, so you can change networks later by editing the
file on any computer. Wi-Fi is brought up in the background — PICO-8 starts
whether or not the network comes up.

If you need something `wifi.txt` cannot express — EAP, a hidden SSID, several
networks — put a complete `wpa_supplicant.conf` on the same partition and it
takes priority.

## 4a. Launch mode (optional)

PICO-8 can start two ways. Edit `pico8.txt` on the same PICO8BOOT volume:

```
mode=prompt
```

or

```
mode=splore
```

`prompt` is the command prompt / editor, and is the default if the file is
missing or both lines stay commented. `splore` is the cartridge browser:
local carts with a gamepad, or the Lexaloffle BBS if Wi-Fi is up.

Online Splore needs a working clock for TLS. This image has CA certificates
but no NTP client yet, so BBS downloads may fail until the clock is set.
Local carts in Splore do not need the network.

## 4b. SSH (optional)

Copy your public key to the boot partition as `authorized_keys`:

```sh
cp ~/.ssh/id_ed25519.pub /Volumes/PICO8BOOT/authorized_keys
```

On first boot the device generates its own host keys onto `/boot/ssh` and keeps
them, so the fingerprint stays stable. Root login is by key only — there is no
password.

```sh
ssh root@<address>
```

You need the IP address for now: there is no mDNS yet, so `pico8.local` will
not resolve. Check your router's client list, or read it from the serial
console.

## 4c. Retroflag GPi Case, version 1 (optional, untested)

The image can drive the case's own LCD, speaker and buttons instead of
HDMI. Open `config.txt` on PICO8BOOT and swap which line has the `#`:

```
#include hdmi.txt
include gpicase.txt
```

What changes in that mode:

- **Screen.** The LCD is on the GPIO header. Its panel is really 240x320
  portrait, and KMS cannot turn it, so our SDL2 build turns the picture
  instead. PICO-8 fills the 240-line height.
- **Sound** comes from the case speaker (PWM on GPIO 18/19).
- **Buttons.** The built-in pad is an Xbox 360-style USB pad and needs no
  setup. If the D-pad does nothing, hold Select (or Start on newer cases)
  and press Up to switch it to hat mode.
- **No serial console.** GPIO 14/15 carry pixel data. Use
  `pico8-launch.log` on PICO8BOOT instead.
- The case's safe-shutdown switch is not wired up. The OS runs from RAM,
  so cutting power is safe for the OS; only a save in progress can be lost.

Nobody has run this on a case yet. The panel timings come from Retroflag's
old firmware settings. If the picture is upside down, change `rotate=90` to
`rotate=270` in `gpicase.txt`. If colours are swapped, change `rgb666-padhi`
to `bgr666-padhi`. The sync signals use the generic overlay's active-high
defaults, matching the legacy timings. Older profiles included
`dtparam=hsync-invert,vsync-invert`; remove that line if present.
Then send the `pico8-launch.log` from PICO8BOOT along with what you saw.

## 5. Boot

Eject the card, put it in the Pi, connect HDMI and a USB keyboard, power on.

PICO-8 should come up fullscreen after a few seconds. It runs under BusyBox
init's `respawn`, so if it exits it is restarted immediately — you should
never land on a shell.

The OS is a ramdisk (`rootfs.cpio.gz` on PICO8BOOT). Carts and saves live
in `pico-8/carts` on the same volume. A power cut mid-save can scramble
the FAT (firmware included). Most carts never save.

Launch mode (`pico8.txt`) and boot-time choices are in
[docs/boot.md](boot.md).

## If nothing appears

There is no getty on this image (PRD 5.5), so a black screen tells you
nothing. Attach a serial adapter to GPIO 14 (TX), 15 (RX) and ground, and
open it at **115200 baud**:

```sh
screen /dev/tty.usbserial-XXXX 115200
```

Kernel messages and the launcher's own errors go there. The launcher reports
exactly what it looked for and where, which is usually enough:

```
pico8-launch: no PICO-8 found on the boot partition.
pico8-launch: found only pico8_64, which is 64-bit ...
```

## Known gaps

- **No mDNS.** `pico8.local` does not resolve; you need the IP address (PRD
  8.3). This is the main thing standing between you and `scp game.p8 pico8:`.
- **Copy-install uses the whole card.** Unzip `pico8-fat-files.zip` onto a
  FAT32 volume of any size. `sdcard.img` is 256 MB if you flash it with Imager.
- **No NTP yet.** Splore HTTPS may fail until the clock is right.
