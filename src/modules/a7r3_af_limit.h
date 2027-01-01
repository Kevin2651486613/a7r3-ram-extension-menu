#ifndef A7R3_AF_LIMIT_H
#define A7R3_AF_LIMIT_H

/* Pure-RAM Focus Area Limit (Sony A9M1/A7R4 2-row x 7-col icon checkbox overlay).
 * Row 0: Wide, Zone, Center, Flex S/M/L, Expand Spot
 * Row 1: Lock-on / Tracking variants of the same 7 modes
 * Zero flash writes, zero proprietary .uxc assets. Keeps at least 1 mode enabled. */

#define A7R3_AF_LIMIT_COUNT 14

int      a7r3_af_limit_install(void);
void     a7r3_af_limit_remove(void);
void     a7r3_af_limit_open(void);
void     a7r3_af_limit_close(void);
int      a7r3_af_limit_is_open(void);
void     a7r3_af_limit_tick(void);

unsigned a7r3_af_limit_get_mask(void);
void     a7r3_af_limit_set_mask(unsigned mask);
int      a7r3_af_limit_is_enabled(int idx);

#endif /* A7R3_AF_LIMIT_H */
