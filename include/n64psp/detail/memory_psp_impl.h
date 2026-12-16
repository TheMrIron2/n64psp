#ifndef N64PSP_DETAIL_MEMORY_PSP_IMPL_H
#define N64PSP_DETAIL_MEMORY_PSP_IMPL_H

#include "n64psp/memory.h"

#include <stdint.h>

#ifndef N64PSP_MEMCPY_PSP_NAME
#error "N64PSP_MEMCPY_PSP_NAME must name the generated function"
#endif

#define N64PSP_MEMCPY_VFPU_THRESHOLD 128

// The caller has aligned the destination and removed the byte tail
static __attribute__((noinline)) void n64psp_copy_unaligned_words(
    unsigned char *su1, const unsigned char *su2, size_t n) {
    if (((uintptr_t)su2 & 3U) == 0) {
        typedef uint32_t CopyWord __attribute__((may_alias));
        CopyWord *out = (CopyWord *)su1;
        const CopyWord *in = (const CopyWord *)su2;
        while (n >= 32) {
            out[0] = in[0];
            out[1] = in[1];
            out[2] = in[2];
            out[3] = in[3];
            out[4] = in[4];
            out[5] = in[5];
            out[6] = in[6];
            out[7] = in[7];
            out += 8;
            in += 8;
            n -= 32;
        }
        while (n >= 4) {
            *out++ = *in++;
            n -= 4;
        }
    } else {
        while (n >= 16) {
            uint32_t w0, w1, w2, w3;
            __asm__ volatile(
                "ulw %0, 0(%4)\n"
                "ulw %1, 4(%4)\n"
                "ulw %2, 8(%4)\n"
                "ulw %3, 12(%4)\n"
                "sw %0, 0(%5)\n"
                "sw %1, 4(%5)\n"
                "sw %2, 8(%5)\n"
                "sw %3, 12(%5)\n"
                : "=&r"(w0), "=&r"(w1), "=&r"(w2), "=&r"(w3)
                : "r"(su2), "r"(su1)
                : "memory");
            su1 += 16;
            su2 += 16;
            n -= 16;
        }
        while (n >= 4) {
            uint32_t word;
            __asm__ volatile(
                "ulw %0, 0(%1)\n"
                "sw %0, 0(%2)\n"
                : "=&r"(word)
                : "r"(su2), "r"(su1)
                : "memory");
            su1 += 4;
            su2 += 4;
            n -= 4;
        }
    }
}

void *N64PSP_MEMCPY_PSP_NAME(void *s1, const void *s2, size_t n) {
    unsigned char *su1 = (unsigned char *)s1;
    const unsigned char *su2 = (const unsigned char *)s2;

    if (n >= N64PSP_MEMCPY_VFPU_THRESHOLD) {
        while ((((uint32_t)su1) & 0xF) != 0) {
            *su1++ = *su2++;
            n--;
        }

        if ((((uint32_t)su2) & 0xF) == 0) {
            while (n >= 64) {
                __asm__ volatile(
                    ".set push\n"
                    ".set noreorder\n"
                    "lv.q c000, 0(%0)\n"
                    "lv.q c010, 16(%0)\n"
                    "lv.q c020, 32(%0)\n"
                    "lv.q c030, 48(%0)\n"
                    "sv.q c000, 0(%1)\n"
                    "sv.q c010, 16(%1)\n"
                    "sv.q c020, 32(%1)\n"
                    "sv.q c030, 48(%1)\n"
                    ".set pop\n"
                    :
                    : "r"(su2), "r"(su1)
                    : "memory");
                su1 += 64;
                su2 += 64;
                n -= 64;
            }

            while (n >= 16) {
                __asm__ volatile(
                    "lv.q c000, 0(%0)\n"
                    "sv.q c000, 0(%1)\n"
                    :
                    : "r"(su2), "r"(su1)
                    : "memory");
                su1 += 16;
                su2 += 16;
                n -= 16;
            }
        } else {
            size_t word_bytes = n & ~(size_t)3;
            n64psp_copy_unaligned_words(su1, su2, word_bytes);
            su1 += word_bytes;
            su2 += word_bytes;
            n -= word_bytes;
        }
    }

    while (n > 0) {
        *su1 = *su2;
        su1++;
        su2++;
        n--;
    }

    return s1;
}

#undef N64PSP_MEMCPY_PSP_NAME

#endif
