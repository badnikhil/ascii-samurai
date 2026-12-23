#!/bin/sh
# Records the headless run of scene flat, plays the recording back, then plays a copy with one
# more key press in it. The replay must print the recording's grid hash; the changed script
# must print another one, or --play is not reading the script at all.
# Runs in a directory without a settings.cfg, so your own settings cannot change the result.
# usage, from the repo root: tools/replay_check.sh <game binary>
set -eu
game=$(realpath "$1")
frames=300
mkdir -p build/replay-check
cd build/replay-check
ln -sfn ../../assets assets

hash_of() { sed -n 's/.*grid hash \([0-9a-f]*\).*/\1/p'; }

recorded=$("$game" --scene flat --headless --frames $frames --record run.script | hash_of)
played=$("$game" --scene flat --headless --frames $frames --play run.script | hash_of)
# step 100 is line 103: two header lines come first
awk 'NR == 103 { print $0 " view +view"; next } { print }' run.script > changed.script
changed=$("$game" --scene flat --headless --frames $frames --play changed.script | hash_of)

if [ -z "$recorded" ] || [ "$played" != "$recorded" ]; then
    echo "replay check: recorded '$recorded', played back '$played'" >&2
    exit 1
fi
if [ -z "$changed" ] || [ "$changed" = "$recorded" ]; then
    echo "replay check: with one more key press: '$changed', without it: '$recorded'" >&2
    exit 1
fi
echo "replay ok: $recorded played back, $changed with one more press"
