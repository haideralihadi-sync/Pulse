#!/bin/sh
set -eu
d=$(mktemp -d)
trap 'rm -f "$d/model" "$d/copy"; rmdir "$d"' EXIT
m="$d/model"
build/pulse "$m" teach "where is the key" "desk" >/dev/null
build/pulse "$m" ask "where is the key?" | grep -q desk
build/pulse "$m" learn cold 5 3 >/dev/null
build/pulse "$m" classify 6 3 | grep -q cold
printf 'abcdabcdabcd' | build/pulse "$m" feed | grep -q abcdabcd
build/pulse "$m" lessons < examples/lessons.tsv >/dev/null
build/pulse "$m" ask "Where are my keys now?" | grep -q bowl
build/pulse "$m" image 0 < examples/zero.txt >/dev/null
build/pulse "$m" image < examples/zero.txt | grep -q '^0$'
cp "$m" "$d/copy"
if printf 'where is the key\tother\nbad row\n' | build/pulse "$m" lessons 2>/dev/null; then exit 1; fi
cmp "$m" "$d/copy"
if build/pulse-small "$m" teach x y 2>/dev/null; then exit 1; fi
cmp "$m" "$d/copy"
build/pulse "$m" forget 0 >/dev/null
build/pulse "$m" ask "where is the key" | grep -q Unsure
printf '\000' >>"$m"
if build/pulse "$m" info 2>/dev/null; then exit 1; fi
echo 'CLI passed'
