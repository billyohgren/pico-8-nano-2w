#!/bin/sh
# Installed as sysinit, after modules and before PICO-8, in diagnostic RAM disk only.
set -u
[ ! -f /boot/display-test.disabled ] || exit 0
exec >> /boot/display-test.log 2>&1
printf '\n[display-test] BEGIN v4 sync polarity sweep uptime='
cat /proc/uptime
mv -f /boot/display-report.txt /boot/display-report.previous.txt 2>/dev/null || true
REPORT=/boot/display-report.txt
capture() {
    printf '\n[display-test] phase=%s\n' "$1" >> "$REPORT"
    sh /usr/sbin/display-report >> "$REPORT" 2>&1
    sync
}
capture before-tests

printf '\n[display-test] starting signals\n'
/usr/sbin/display-test signals &
test_pid=$!
# Seven 6-second stages; bound the run if a page flip stalls.
( sleep 60; kill -TERM "$test_pid" 2>/dev/null; sleep 3; kill -KILL "$test_pid" 2>/dev/null ) &
watchdog_pid=$!
wait "$test_pid"
result=$?
kill "$watchdog_pid" 2>/dev/null || true
wait "$watchdog_pid" 2>/dev/null || true
printf '[display-test] signals exit=%s\n' "$result"
sync
capture after-tests
printf '\n[display-test] tests finished; starting normal PICO-8 launcher\n'
sync
(
    sleep 10
    capture pico8-after-10s
    printf '\n[display-test] COMPLETE\n'
    sync
) &
exit 0
