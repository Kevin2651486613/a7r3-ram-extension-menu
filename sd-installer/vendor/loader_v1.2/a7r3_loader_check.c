#include "a7r3_loader_check.h"

#define ET_DYN  3u
#define EM_ARM  40u

static uint32_t rd16le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

int a7r3_loader_check_plugin(const uint8_t *p, unsigned long n,
                             unsigned long min_len, unsigned long max_len)
{
    if (!p || n < min_len || n > max_len || n < 52u)
        return -1;
    if (p[0] != 0x7fu || p[1] != 'E' || p[2] != 'L' || p[3] != 'F')
        return -2;
    if (p[4] != 1u || p[5] != 1u)          /* ELFCLASS32, ELFDATA2LSB */
        return -3;
    if (rd16le(p + 16) != ET_DYN)
        return -4;
    if (rd16le(p + 18) != EM_ARM)
        return -5;
    return 0;
}
