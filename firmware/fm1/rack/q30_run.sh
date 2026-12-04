#!/bin/bash
# SPDX-License-Identifier: GPL-3.0
# FM1 Phase 2: licensed GPL-3.0, see LICENSE; third-party code and its licences: NOTICE.md.
# q30_cost over the whole bank: one line a preset: the name, then thousands of instructions a 256-frame block (callgrind) for
#   4 notes, 4 notes + drums, 6 notes, 6 notes + drums, each as: both cores, the first core, the second core's job.
#   OUT=build dir  JOBS=2  bash q30_run.sh > q30-LABEL.tsv        (needs valgrind; Q30_Q passes a quality mask to a RACK_BENCH_AB build)
cd "$(dirname "$0")"
export BIN="$(pwd)/${OUT:-build/host}/q30_cost"
one() {
  n="$1"; r=""
  for a in "4 0" "4 1" "6 0" "6 1"; do
    set -- $a
    for m in 0 1 2; do
      t=$(mktemp)
      b=60; [ "$2" = 1 ] && b=344
      valgrind --tool=callgrind --instr-atstart=no --collect-atstart=no --callgrind-out-file=$t.cg $BIN "$n" $1 $2 $m $b >/dev/null 2>&1
      v=$(callgrind_annotate $t.cg 2>/dev/null | sed -n 's/^\([0-9,]*\) (100.0%)  PROGRAM TOTALS.*/\1/p' | tr -d , | awk -v b=$b '{printf "%.1f", $1/b/1000}')
      rm -f $t $t.cg; r="$r\t$v"
    done
  done
  printf "%s$r\n" "$n"
}
export -f one
$BIN --names | sed 1d | tr ' ' '_' | xargs -P ${JOBS:-2} -I{} bash -c 'one {}' | sort
