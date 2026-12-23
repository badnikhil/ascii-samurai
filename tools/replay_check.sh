#!/bin/sh
# Records the built-in headless run, plays the recording back, then plays a copy with one
# more key press in it. The replay must print the recording's grid hash; the changed script
# must print another one, or --play is not reading the script at all.
# usage: tools/replay_check.sh <game binary>
set -eu
game=$1
frames=300
script=build/replay.script
changed_script=build/replay-view.script

hash_of() { sed -n 's/.*grid hash \([0-9a-f]*\).*/\1/p'; }

recorded=$("$game" --headless --frames $frames --record $script | hash_of)
played=$("$game" --headless --frames $frames --play $script | hash_of)
# step 100 is line 103: two header lines come first
awk 'NR == 103 { print $0 " view +view"; next } { print }' $script > $changed_script
changed=$("$game" --headless --frames $frames --play $changed_script | hash_of)

if [ -z "$recorded" ] || [ "$played" != "$recorded" ]; then
    echo "replay check: recorded '$recorded', played back '$played'" >&2
    exit 1
fi
if [ -z "$changed" ] || [ "$changed" = "$recorded" ]; then
    echo "replay check: with one more key press: '$changed', without it: '$recorded'" >&2
    exit 1
fi
echo "replay ok: $recorded played back, $changed with one more press"
