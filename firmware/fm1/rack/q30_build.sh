#!/bin/sh
# SPDX-License-Identifier: GPL-3.0
# FM1 Phase 2: licensed GPL-3.0, see LICENSE; third-party code and its licences: NOTICE.md.
# q30_cost (2.51): the per-block cost tool, linked with the objects build_host.sh made (OUT, default build/host):
#   sh build_host.sh && sh q30_build.sh && sh q30_run.sh LABEL
set -e
cd "$(dirname "$0")"
OUT="${OUT:-build/host}"
RACK_FLAGS="${RACK_FLAGS:-}"
CLF="-DRACK_DRUMS -DRACK_HOST_CHECKS"
${CC:-cc} $CLF $RACK_FLAGS -O2 -ffp-contract=off -std=gnu99 -w -c q30_cost.c -o $OUT/q30_cost.oq
${CXX:-c++} -o $OUT/q30_cost $(ls $OUT/*.o | grep -v rack_host.o) $OUT/q30_cost.oq -lm -lpthread
echo "built $OUT/q30_cost"
