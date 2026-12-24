#!/bin/sh
# Runs the real window loop on SDL's offscreen video driver (nothing appears on a screen),
# interrupts it as Ctrl-C would, and looks at what it recorded: the loop must have run
# simulation steps, and the interrupt must have ended it in the ordinary way.
# usage, from the repo root: tools/window_check.sh <game binary>
set -eu
game=$(realpath "$1")
mkdir -p build/window-check
cd build/window-check
ln -sfn ../../assets assets

# opening the window takes about a second, longer on a busy machine: then it gets more time
for seconds in 2 5 15; do
    rm -f run.script
    status=0
    env -u DISPLAY -u WAYLAND_DISPLAY SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy \
        timeout --preserve-status -k 5 -s INT $seconds \
        "$game" --scene flat --windowed --record run.script > out.txt 2>&1 || status=$?
    if grep -Eq '^(SDL init|SDL window|GL context):' out.txt; then
        echo "window check SKIPPED, no offscreen window here: $(tail -n 1 out.txt)"
        exit 0
    fi
    if [ $status -eq 0 ] && grep -q '^recorded [1-9]' out.txt; then
        echo "window ok: $(cat out.txt)"
        exit 0
    fi
done
echo "window check: exit status $status and no step recorded in $seconds s; the game said:" >&2
cat out.txt >&2
exit 1
