/* Shared ABI for prebuilt/a7r3_dma.ko (USB 3.0 PC Remote PTP raw burst offload). */
#ifndef A7R3_DMA_ABI_H
#define A7R3_DMA_ABI_H

#include <stdint.h>

#define A7R3_DMA_DEV_PATH      "/dev/a7r3_dma"
#define A7R3_DMA_DEV_ALT       "/tmp_bt/a7r3_dma"

#define A7R3_CRAW_FRAME_BYTES  42560000U   /* 8000 x 5320 */
#define A7R3_CRAW_SLOT_STRIDE  0x02a00000U /* 42 MiB */

#define A7R3_DMA_SLOT_RING_MAX 128U

struct a7r3_dma_copy_req {
    uint32_t src_pa;
    uint32_t dst_pa;
    uint32_t len;
    uint32_t flags;
    int32_t  status;
};

struct a7r3_dma_slot_rec {
    uint32_t seq;
    uint32_t pa;
    uint32_t bytes;
    uint32_t ts_ms;
};

struct a7r3_dma_slots_info {
    uint32_t write_seq;
    uint32_t armed;
    uint32_t last_pa;
    uint32_t last_bytes;
    uint32_t count;
    struct a7r3_dma_slot_rec records[A7R3_DMA_SLOT_RING_MAX];
};

_Static_assert(sizeof(struct a7r3_dma_copy_req) == 20u, "a7r3_dma_copy_req ABI mismatch");
_Static_assert(sizeof(struct a7r3_dma_slots_info) == 2068u, "a7r3_dma_slots_info ABI mismatch");

#define A7R3_DMA_IOC_COPY   0xc0144101U /* _IOWR('A', 1, struct a7r3_dma_copy_req) */
#define A7R3_DMA_IOC_SLOTS  0x88144102U /* _IOR('A',  2, struct a7r3_dma_slots_info) */
#define A7R3_DMA_IOC_ARM    0x40044103U /* _IOW('A',  3, uint32_t) */

#endif /* A7R3_DMA_ABI_H */
