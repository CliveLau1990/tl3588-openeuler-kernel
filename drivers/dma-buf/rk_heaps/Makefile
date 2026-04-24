# SPDX-License-Identifier: GPL-2.0
obj-$(CONFIG_DMABUF_HEAPS_ROCKCHIP) += rk-dma-heap.o

obj-$(CONFIG_DMABUF_HEAPS_DEFERRED_FREE) 		+= deferred-free-helper.o
obj-$(CONFIG_DMABUF_HEAPS_PAGE_POOL)			+= page_pool.o
obj-$(CONFIG_DMABUF_HEAPS_ROCKCHIP_SYSTEM)		+= rk-system-heap.o
obj-$(CONFIG_DMABUF_HEAPS_ROCKCHIP_SRAM)		+= rk-sram-heap.o

# 二选一 rk_cma_heap.o or rk-cma-heap.o
rk-cma-heap-objs := rk-dma-cma.o rk-cma-heap.o
# obj-$(CONFIG_DMABUF_HEAPS_ROCKCHIP_CMA_HEAP) 		+= rk-cma-heap.o
obj-$(CONFIG_DMABUF_HEAPS_ROCKCHIP_CMA_HEAP)		+= rk_cma_heap.o
