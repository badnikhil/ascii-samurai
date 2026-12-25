#!/bin/sh
# No source file is longer than 500 lines. The older ones that are stand in length_exceptions.txt at
# the length they had: they may shrink, and then their number goes down with them, but never grow.
#   sh tools/length_check.sh        from the repo root; make test runs it
MOST=500
LIST=tools/length_exceptions.txt
wc -l src/*.[ch] tests/*.[ch] assets/look/*.glsl | awk -v most=$MOST -v list=$LIST '
BEGIN {
    while ((getline line < list) > 0) {
        if (split(line, field) == 2 && field[1] !~ /^#/) allowed[field[2]] = field[1]
    }
}
$2 == "total" { next }
{ lines[$2] = $1 }
END {
    for (file in lines) {
        limit = file in allowed ? allowed[file] : most
        if (lines[file] > limit) {
            print file ": " lines[file] " lines, at most " limit ": find the second module inside"
            bad = 1
        }
    }
    for (file in allowed) {
        if (lines[file] <= most) {
            print list ": take out " file ", it is no exception any more"
            bad = 1
        } else if (lines[file] < allowed[file]) {
            print list ": " file " has " lines[file] " lines now, not " allowed[file] ": lower it"
            bad = 1
        }
    }
    exit bad
}' || exit 1
echo "length-check ok"
