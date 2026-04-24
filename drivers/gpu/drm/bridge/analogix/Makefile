# SPDX-License-Identifier: GPL-2.0-only
ifeq ($(CONFIG_ROCKCHIP_ANALOGIX_DP),y)
analogix_dp-objs := rockchip-analogix-dp/analogix_dp_core.o \
					rockchip-analogix-dp/analogix_dp_reg.o \
					analogix-i2c-dptx.o
else
analogix_dp-objs := analogix_dp_core.o analogix_dp_reg.o analogix-i2c-dptx.o
endif
obj-$(CONFIG_DRM_ANALOGIX_ANX6345) += analogix-anx6345.o
obj-$(CONFIG_DRM_ANALOGIX_ANX78XX) += analogix-anx78xx.o
obj-$(CONFIG_DRM_ANALOGIX_DP) += analogix_dp.o
