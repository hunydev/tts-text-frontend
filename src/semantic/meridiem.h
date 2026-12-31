#ifndef TTF_MERIDIEM_H
#define TTF_MERIDIEM_H

#include <stddef.h>

/* PM, p.m., am, A.M. after a time at q, one space allowed: the end, with *pm set, or 0. The last
   dot is part of it; a caller whose language ends its sentences with a dot gives that one back. */
static inline size_t ttf_meridiem_end(const char *t, size_t n, size_t q, int *pm) {
    size_t p = q < n && t[q] == ' ' ? q + 1 : q, z = p + 1;
    int dotted;
    if (p >= n || ((t[p] | 0x20) != 'a' && (t[p] | 0x20) != 'p'))
        return 0;
    dotted = z < n && t[z] == '.';
    if (dotted)
        z += z + 1 < n && t[z + 1] == ' ' ? 2 : 1;
    if (z >= n || (t[z] | 0x20) != 'm')
        return 0;
    ++z;
    if (dotted && z < n && t[z] == '.')
        ++z;
    if (z < n && ((t[z] >= '0' && t[z] <= '9') || ((t[z] | 0x20) >= 'a' && (t[z] | 0x20) <= 'z')))
        return 0;
    *pm = (t[p] | 0x20) == 'p';
    return z;
}

#endif
