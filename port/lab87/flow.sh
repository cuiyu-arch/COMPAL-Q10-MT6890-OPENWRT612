#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
work=$1
mkdir "$work/flow"
cp port/lab73/{q10_qdma_flow.c,select.inc,drain.inc,Makefile} "$work/flow/"
sed -i 's/MODULE_VERSION("73.0")/MODULE_VERSION("87.0")/' "$work/flow/q10_qdma_flow.c"
