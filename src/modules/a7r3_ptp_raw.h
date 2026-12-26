#ifndef A7R3_PTP_RAW_H
#define A7R3_PTP_RAW_H

/* USB 3.0 PC Remote PTP raw burst offload (Phase 1C).
 * Pure-RAM, default OFF so stock PC Remote / Imaging Edge remain untouched.
 * When enabled:
 *   1. Ensures a7r3_dma.ko is loaded (A7R3EXT\A7R3_DMA.KO) and /tmp_bt/a7r3_dma exists.
 *   2. Updates libInfraUsbCmn.so remotepc_desc_tbl bulk EPs (0x81/0x02) bMaxBurst -> 15.
 *   3. Hooks libptp.so PTPT_{get_buffer,recv_data,send_data,close} for opcodes 0x9F01..0x9F05.
 * Turning OFF restores original GOT slots and sscomp pointers cleanly. */
int  a7r3_ptp_raw_install(void);
void a7r3_ptp_raw_remove(void);
void a7r3_ptp_raw_tick(void);
void a7r3_ptp_raw_reset(void);

int  a7r3_ptp_raw_is_ready(void);
int  a7r3_ptp_raw_get_enabled(void);
void a7r3_ptp_raw_set_enabled(int on);

/* Bitmask: bit0=burst15_patched, bit1=dma_ko_ready, bit2=ptp_hooks_installed. */
unsigned a7r3_ptp_raw_get_status(void);

#endif /* A7R3_PTP_RAW_H */
