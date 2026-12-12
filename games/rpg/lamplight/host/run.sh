#!/bin/sh
# run.sh scen/NAME.txt [more...]: fresh save per scenario, frames and logs in out/
cd "$(dirname "$0")" && make -s all || exit 1
mkdir -p out
rc=0
for f in "$@"; do
  n=$(basename "$f" .txt)
  ./lamp-sim -n -s "out/$n.bin" -o out "$f" > "out/$n.log" 2>&1 || rc=1
  tail -1 "out/$n.log" | sed "s/^/$n: /"
done
exit $rc
