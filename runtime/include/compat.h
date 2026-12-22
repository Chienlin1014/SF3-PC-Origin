// Forced into every file (/FI): the few GCC spellings the hardware layer uses, for MSVC.
#pragma once
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#include <stdlib.h>
#define __attribute__(x)
#define __builtin_expect(x, y) (x)
#define __builtin_bswap16 _byteswap_ushort
#define __builtin_bswap32 _byteswap_ulong
#define __builtin_return_address(n) _ReturnAddress()
#define __builtin_popcount __popcnt
#endif
