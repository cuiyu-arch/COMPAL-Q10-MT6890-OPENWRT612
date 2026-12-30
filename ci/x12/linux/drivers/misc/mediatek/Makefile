# Trimmed from the vendor drivers/misc/mediatek/Makefile: only the CCCI/modem
# subtrees we extracted are referenced; the rest of the vendor tree stays out.

# our 4.19->6.12 API shim, force-included into every file of this subtree
subdir-ccflags-y += -include linux/mtk_ccci_compat.h
subdir-ccflags-y += -I$(srctree)/drivers/misc/mediatek/include
subdir-ccflags-y += -I$(srctree)/drivers/misc/mediatek/include/mt-plat/$(CONFIG_MTK_ECCCI_PLATFORM)/include/
subdir-ccflags-y += -I$(srctree)/drivers/misc/mediatek/include/mt-plat/
subdir-ccflags-y += -I$(srctree)/drivers/misc/mediatek/include/mt-plat/pmic/
subdir-ccflags-y += -I$(srctree)/drivers/misc/mediatek/pmic/include/
subdir-ccflags-y += -I$(srctree)/drivers/misc/mediatek/pmic/include/mt6330/
subdir-ccflags-y += -I$(srctree)/drivers/misc/mediatek/dbgtop/

obj-$(CONFIG_MTK_CCCI_DEVICES) += ccci_util/
ifeq ($(CONFIG_MTK_ECCCI_DRIVER),m)
ccflags-y += $(addprefix -I$(srctree)/drivers/misc/mediatek/,eccci eccci/inc eccci/hif eccci/fsm eccci/port eccci/udc eccci/udc/udc_lib_inc eccci/mt6890 ccmni include conn_md/include)
obj-m += x12_ccci.o
x12_ccci-y := x12_ccci_init.o ccmni/ccmni.o \
 eccci/ccci_core.o eccci/ccci_bm.o eccci/ccci_modem.o \
 eccci/ccci_rtc.o eccci/modem_sys1.o eccci/ccci_md_clk.o \
 eccci/fsm/ccci_fsm.o eccci/fsm/ccci_fsm_ioctl.o \
 eccci/fsm/ccci_fsm_monitor.o eccci/fsm/ccci_fsm_poller.o \
 eccci/fsm/ccci_fsm_scp.o eccci/fsm/ccci_fsm_ee.o eccci/fsm/ccci_fsm_sys.o \
 eccci/fsm/mdee_dumper_v1.o eccci/fsm/mdee_dumper_v2.o \
 eccci/fsm/mdee_dumper_v3.o eccci/fsm/mdee_dumper_v5.o \
 eccci/hif/ccci_hif.o eccci/hif/ccci_hif_dpmaif.o eccci/hif/dpmaif_drv.o \
 eccci/hif/ccci_ringbuf.o eccci/hif/ccci_hif_ccif.o \
 eccci/port/port_cfg.o eccci/port/port_char.o eccci/port/port_ctlmsg.o \
 eccci/port/port_udc.o eccci/port/port_ipc.o eccci/port/port_net.o \
 eccci/port/port_poller.o eccci/port/port_proxy.o eccci/port/port_rpc.o \
 eccci/port/port_smem.o eccci/port/port_sysmsg.o eccci/port/ccci_swtp.o \
 eccci/udc/udc.o eccci/mt6890/ccci_platform.o \
 eccci/mt6890/md_sys1_platform.o eccci/mt6890/ap_md_reg_dump.o \
 eccci/mt6890/ccci_pmic_glue.o
else
obj-$(CONFIG_MTK_NET_CCMNI) += ccmni/
obj-$(CONFIG_MTK_ECCCI_DRIVER) += eccci/
endif
