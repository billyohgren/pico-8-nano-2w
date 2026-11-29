#!/bin/sh
# Run in the existing Linux build container, after a normal image build:
# docker compose run --rm -T buildroot sh /src/scripts/build-display-diagnostic.sh
# Produces a separate RAM disk; never changes the normal Buildroot target/image.
set -eu
if [ "${1:-}" != --fakeroot ]; then
    exec /build/host/bin/fakeroot -- sh "$0" --fakeroot
fi

STAGE=$(mktemp -d /build/display-diagnostic-v4.XXXXXX)
mkdir -p "$STAGE/root" /src/output
# A fresh directory prevents files from an earlier diagnostic build leaking in.
cd "$STAGE/root"
gzip -dc /build/images/rootfs.cpio.gz | cpio -idm --quiet
cp /src/scripts/display-report.sh usr/sbin/display-report
cp /src/board/pico8/diagnostics/run.sh usr/sbin/display-diagnostic
/build/host/bin/arm-none-linux-gnueabihf-gcc -std=c11 -Wall -Wextra -Werror -O2 \
    $(/build/host/bin/pkg-config --cflags sdl2) \
    /src/board/pico8/diagnostics/display-test.c -o usr/sbin/display-test \
    $(/build/host/bin/pkg-config --libs sdl2)
chmod 0755 usr/sbin/display-report usr/sbin/display-diagnostic usr/sbin/display-test
chown 0:0 usr/sbin/display-report usr/sbin/display-diagnostic usr/sbin/display-test
# Run exactly once per boot, after modules. No change to PICO-8 supervision.
sed -i '\|^::sysinit:/etc/init.d/S25modules start$|a ::sysinit:/usr/sbin/display-diagnostic' etc/inittab
test "$(grep -c '^::sysinit:/usr/sbin/display-diagnostic$' etc/inittab)" = 1
find . -print0 | cpio --null -o -H newc --quiet | gzip -9 > "$STAGE/rootfs.cpio.gz"
cp /src/board/pico8/diagnostics/README.txt "$STAGE/README.txt"
python3 - "$STAGE" <<'PY'
import pathlib, sys, zipfile
stage = pathlib.Path(sys.argv[1])
profile = pathlib.Path('/src/board/pico8/rpi-zero2w/gpicase.txt').read_text()
assert profile.count('dtparam=rotate=90') == 1
# v4 changes signals at runtime only; the profile is the plain rotation-disabled
# baseline, so the sweep starts from DPI_C=0x00012801 (also undoes v3's de-invert).
profile = profile.replace('dtparam=rotate=90', 'dtparam=rotate=0')
(stage / 'gpicase.txt').write_text(profile)
output = pathlib.Path('/src/output/gpicase-display-diagnostic-v4.zip')
with zipfile.ZipFile(output, 'w', zipfile.ZIP_DEFLATED) as archive:
    for name in ('rootfs.cpio.gz', 'gpicase.txt', 'README.txt'):
        archive.write(stage / name, name)
print(output)
PY
python3 /src/scripts/tests/check-display-package.py
