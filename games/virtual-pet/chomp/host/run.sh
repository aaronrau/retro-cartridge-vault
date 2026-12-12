#!/bin/sh
# run.sh scen/NAME.txt [more...]: fresh pet per scenario, frames in out/
cd "$(dirname "$0")" && make -s chomp-sim || exit 1
rc=0
for f in "$@"; do
  n=$(basename "$f" .txt)
  ./chomp-sim -n -s "out/$n.bin" -o out "$f" > "out/$n.log" 2>&1 || rc=1
  tail -1 "out/$n.log" | sed "s/^/$n: /"
done
exit $rc
