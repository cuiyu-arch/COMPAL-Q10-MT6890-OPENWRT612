#!/usr/bin/env bash
# Called after the kernel and Module.symvers have been built.
set -euo pipefail
k=$1
work=$2
out=$3
mkdir -p "$work/drivers" "$out/external"
cp -R ci/nandx "$work/nandx"
patch -s -d "$work/nandx" --fuzz=0 --batch --forward -p1 <ci/lab86/nandx.patch
cp port/lab18/{q10_rate.c,q10_dvfs.c,hw.h,opp.h,steps.h,sim.h,measure.h} \
   port/product1/q10_cpu_clock.c port/product2/{m2_lvts_v5.c,m2_soc_temp_lvts.c,soc_temp_lvts.h,q10_nxp_station.h} \
   port/rf-pmic/{q10_rf_pmic.c,q10-rf-lp-apply.h,q10-rf-lp-table.h} "$work/drivers/"
cp port/lab59/{q10_buttons.c,button-policy.h,buttons.c} \
   port/lab63/{q10_qdma_trial.c,q10_usb_diag.c,Makefile} "$work/drivers/"
cat >>"$work/drivers/Makefile" <<'EOF'
obj-m += q10_buttons.o q10_cpu_clock.o q10_rf_pmic.o q10_dvfs.o q10_rate.o q10_lvts.o
q10_lvts-y := m2_soc_temp_lvts.o m2_lvts_v5.o
EOF
python3 port/lab86/pmic.py "$work/drivers"
bash port/lab89/flow.sh "$work"
for mod in nandx drivers flow; do
    make -s -C "$k" -j"$JOBS" M="$work/$mod" modules
    cp "$work/$mod"/*.ko "$out/external/"
done
for name in pmt_repartition1 nandx_repartition1 dvfs rate cpu_clock lvts rf_pmic buttons qdma_trial qdma_flow usb_diag; do
    test -s "$out/external/q10_$name.ko"
done
aarch64-linux-gnu-gcc -static -Os -Wall -Wextra -Werror port/repartition1/q10-root.c -o "$out/q10-root"

wifi="$work/nxp"
cp -R ci/nxp-mwifiex "$wifi"
python3 ci/lab25/wifi.py "$wifi" "$k" >"$work/flags"
python3 port/lab56/wifi.py "$wifi"
mapfile -t flags <"$work/flags"
make -s -C "$k" -j"$JOBS" M="$wifi" PWD="$wifi" KERNELDIR="$k" "${flags[@]}" \
    CONFIG_IMX_SUPPORT=n CONFIG_WIFI_DIRECT_SUPPORT=n CONFIG_MFG_CMD_SUPPORT=n modules
for name in mlan moal; do
    aarch64-linux-gnu-strip --strip-debug -o "$out/external/$name.ko" "$wifi/$name.ko"
done
