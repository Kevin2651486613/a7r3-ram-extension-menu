#ifndef A7R3_LOADER_CHECK_H
#define A7R3_LOADER_CHECK_H

#include <stdint.h>

/* Pure checks (no camera APIs) so they can be unit-tested on the host.
 * Returns 0 when `p[0..n)` is an ELF32 little-endian ARM shared object (ET_DYN, EM_ARM)
 * and n is within [min_len, max_len]; negative otherwise. */
int a7r3_loader_check_plugin(const uint8_t *p, unsigned long n,
                             unsigned long min_len, unsigned long max_len);

#endif /* A7R3_LOADER_CHECK_H */
