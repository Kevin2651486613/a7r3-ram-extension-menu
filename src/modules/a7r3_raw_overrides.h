#ifndef A7R3_RAW_OVERRIDES_H
#define A7R3_RAW_OVERRIDES_H

/* Switches off single RAW corrections (bits: A7R3_RAW_OV_BIT_* in a7r3_fl4_abi.h).
 * Bit set = correction bypassed. Never saved: every session starts at stock. */

int      a7r3_raw_overrides_install(void);
void     a7r3_raw_overrides_remove(void); /* puts everything back to stock */
void     a7r3_raw_overrides_reset(void);  /* same, also when is_ready() is 0 */

int      a7r3_raw_overrides_is_ready(void);
int      a7r3_raw_overrides_has_kmod(void);    /* 0: a7r3_fl4.ko missing or too old */
int      a7r3_raw_overrides_was_refused(void); /* 1: the last switch failed */
unsigned a7r3_raw_overrides_get_mask(void);
int      a7r3_raw_overrides_get(unsigned bits);
void     a7r3_raw_overrides_set(unsigned bits, int on);

#endif /* A7R3_RAW_OVERRIDES_H */
