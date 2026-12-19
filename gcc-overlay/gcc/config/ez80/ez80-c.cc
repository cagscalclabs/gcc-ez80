/* Copyright (C) 2026 The gcc-ez80 contributors.

   This file is part of GCC.

   GCC is free software; you can redistribute it and/or modify it
   under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3, or (at your option)
   any later version.

   GCC is distributed in the hope that it will be useful, but WITHOUT
   ANY WARRANTY; without even the implied warranty of MERCHANTABILITY
   or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public
   License for more details.

   You should have received a copy of the GNU General Public License
   along with GCC; see the file COPYING3.  If not see
   <http://www.gnu.org/licenses/>.  */

/* C preprocessor macros for the eZ80 port.  */

#define IN_TARGET_CODE 1

#include "config.h"
#include "system.h"
#include "coretypes.h"
#include "tm.h"
#include "c-family/c-common.h"
#include "c-family/c-pragma.h"

/* Macros ez80-clang predefines that GCC does not, with ez80-clang's exact
   values.  CEdev's <stdint.h> and <inttypes.h> are written against them.
   Generated from `ez80-clang -dM -E -x c /dev/null'.  */
static const char *const ez80_clang_macros[] = {
  "_EZ80=1",
  "__LITTLE_ENDIAN__=1",
  "__CHAR_MAX__=127",
  "__UCHAR_MAX__=255",
  "__USHRT_MAX__=65535",
  "__UINT_MAX__=16777215U",
  "__ULONG_MAX__=4294967295UL",
  "__ULONG_LONG_MAX__=18446744073709551615ULL",
  "__FPCLASS_SNAN=0x0001",
  "__FPCLASS_QNAN=0x0002",
  "__FPCLASS_NEGINF=0x0004",
  "__FPCLASS_NEGNORMAL=0x0008",
  "__FPCLASS_NEGSUBNORMAL=0x0010",
  "__FPCLASS_NEGZERO=0x0020",
  "__FPCLASS_POSZERO=0x0040",
  "__FPCLASS_POSSUBNORMAL=0x0080",
  "__FPCLASS_POSNORMAL=0x0100",
  "__FPCLASS_POSINF=0x0200",
  "__BOOL_WIDTH__=8",
  "__INT16_C_SUFFIX__=",
  "__INT16_FMTd__=\"hd\"",
  "__INT16_FMTi__=\"hi\"",
  "__INT32_C_SUFFIX__=L",
  "__INT32_FMTd__=\"ld\"",
  "__INT32_FMTi__=\"li\"",
  "__INT64_C_SUFFIX__=LL",
  "__INT64_FMTd__=\"lld\"",
  "__INT64_FMTi__=\"lli\"",
  "__INT8_C_SUFFIX__=",
  "__INT8_FMTd__=\"hhd\"",
  "__INT8_FMTi__=\"hhi\"",
  "__INTMAX_C_SUFFIX__=LL",
  "__INTMAX_FMTd__=\"lld\"",
  "__INTMAX_FMTi__=\"lli\"",
  "__INTPTR_FMTd__=\"d\"",
  "__INTPTR_FMTi__=\"i\"",
  "__INT_FAST16_FMTd__=\"hd\"",
  "__INT_FAST16_FMTi__=\"hi\"",
  "__INT_FAST32_FMTd__=\"ld\"",
  "__INT_FAST32_FMTi__=\"li\"",
  "__INT_FAST64_FMTd__=\"lld\"",
  "__INT_FAST64_FMTi__=\"lli\"",
  "__INT_FAST8_FMTd__=\"hhd\"",
  "__INT_FAST8_FMTi__=\"hhi\"",
  "__INT_LEAST16_FMTd__=\"hd\"",
  "__INT_LEAST16_FMTi__=\"hi\"",
  "__INT_LEAST32_FMTd__=\"ld\"",
  "__INT_LEAST32_FMTi__=\"li\"",
  "__INT_LEAST64_FMTd__=\"lld\"",
  "__INT_LEAST64_FMTi__=\"lli\"",
  "__INT_LEAST8_FMTd__=\"hhd\"",
  "__INT_LEAST8_FMTi__=\"hhi\"",
  "__LLONG_WIDTH__=64",
  "__POINTER_WIDTH__=24",
  "__PTRDIFF_FMTd__=\"d\"",
  "__PTRDIFF_FMTi__=\"i\"",
  "__SIZE_FMTX__=\"X\"",
  "__SIZE_FMTo__=\"o\"",
  "__SIZE_FMTu__=\"u\"",
  "__SIZE_FMTx__=\"x\"",
  "__UINT16_C_SUFFIX__=",
  "__UINT16_FMTX__=\"hX\"",
  "__UINT16_FMTo__=\"ho\"",
  "__UINT16_FMTu__=\"hu\"",
  "__UINT16_FMTx__=\"hx\"",
  "__UINT32_C_SUFFIX__=UL",
  "__UINT32_FMTX__=\"lX\"",
  "__UINT32_FMTo__=\"lo\"",
  "__UINT32_FMTu__=\"lu\"",
  "__UINT32_FMTx__=\"lx\"",
  "__UINT64_C_SUFFIX__=ULL",
  "__UINT64_FMTX__=\"llX\"",
  "__UINT64_FMTo__=\"llo\"",
  "__UINT64_FMTu__=\"llu\"",
  "__UINT64_FMTx__=\"llx\"",
  "__UINT8_C_SUFFIX__=",
  "__UINT8_FMTX__=\"hhX\"",
  "__UINT8_FMTo__=\"hho\"",
  "__UINT8_FMTu__=\"hhu\"",
  "__UINT8_FMTx__=\"hhx\"",
  "__UINTMAX_C_SUFFIX__=ULL",
  "__UINTMAX_FMTX__=\"llX\"",
  "__UINTMAX_FMTo__=\"llo\"",
  "__UINTMAX_FMTu__=\"llu\"",
  "__UINTMAX_FMTx__=\"llx\"",
  "__UINTMAX_WIDTH__=64",
  "__UINTPTR_FMTX__=\"X\"",
  "__UINTPTR_FMTo__=\"o\"",
  "__UINTPTR_FMTu__=\"u\"",
  "__UINTPTR_FMTx__=\"x\"",
  "__UINTPTR_WIDTH__=24",
  "__UINT_FAST16_FMTX__=\"hX\"",
  "__UINT_FAST16_FMTo__=\"ho\"",
  "__UINT_FAST16_FMTu__=\"hu\"",
  "__UINT_FAST16_FMTx__=\"hx\"",
  "__UINT_FAST32_FMTX__=\"lX\"",
  "__UINT_FAST32_FMTo__=\"lo\"",
  "__UINT_FAST32_FMTu__=\"lu\"",
  "__UINT_FAST32_FMTx__=\"lx\"",
  "__UINT_FAST64_FMTX__=\"llX\"",
  "__UINT_FAST64_FMTo__=\"llo\"",
  "__UINT_FAST64_FMTu__=\"llu\"",
  "__UINT_FAST64_FMTx__=\"llx\"",
  "__UINT_FAST8_FMTX__=\"hhX\"",
  "__UINT_FAST8_FMTo__=\"hho\"",
  "__UINT_FAST8_FMTu__=\"hhu\"",
  "__UINT_FAST8_FMTx__=\"hhx\"",
  "__UINT_LEAST16_FMTX__=\"hX\"",
  "__UINT_LEAST16_FMTo__=\"ho\"",
  "__UINT_LEAST16_FMTu__=\"hu\"",
  "__UINT_LEAST16_FMTx__=\"hx\"",
  "__UINT_LEAST32_FMTX__=\"lX\"",
  "__UINT_LEAST32_FMTo__=\"lo\"",
  "__UINT_LEAST32_FMTu__=\"lu\"",
  "__UINT_LEAST32_FMTx__=\"lx\"",
  "__UINT_LEAST64_FMTX__=\"llX\"",
  "__UINT_LEAST64_FMTo__=\"llo\"",
  "__UINT_LEAST64_FMTu__=\"llu\"",
  "__UINT_LEAST64_FMTx__=\"llx\"",
  "__UINT_LEAST8_FMTX__=\"hhX\"",
  "__UINT_LEAST8_FMTo__=\"hho\"",
  "__UINT_LEAST8_FMTu__=\"hhu\"",
  "__UINT_LEAST8_FMTx__=\"hhx\"",
  "__INT24_TYPE__=int",
  "__UINT24_TYPE__=unsigned int",
  "__INT24_MAX__=8388607",
  "__UINT24_MAX__=16777215U",
  "__INT24_C_SUFFIX__=",
  "__UINT24_C_SUFFIX__=U",
  "__INT24_FMTd__=\"d\"",
  "__INT24_FMTi__=\"i\"",
  "__UINT24_FMTu__=\"u\"",
  "__UINT24_FMTx__=\"x\"",
  "__UINT24_FMTX__=\"X\"",
  "__UINT24_FMTo__=\"o\"",
  "__SIZEOF_INT24__=3",
};

/* ez80-clang builtins that GCC lacks, written in terms of GCC's generic
   builtins.  CEdev's <stdbit.h> and <ez80_builtin.h> call some of them
   without checking __has_builtin.  (int is 24 bits wide.)  */
static const char *const ez80_clang_builtins[] = {
  "__builtin_clzc(x)=__builtin_clzg((unsigned char)(x), 8)",
  "__builtin_clzs(x)=__builtin_clzg((unsigned short)(x), 16)",
  "__builtin_clzi48(x)=__builtin_clzg((unsigned __int48)(x), 48)",
  "__builtin_ctzc(x)=__builtin_ctzg((unsigned char)(x), 8)",
  "__builtin_ctzs(x)=__builtin_ctzg((unsigned short)(x), 16)",
  "__builtin_ctzi48(x)=__builtin_ctzg((unsigned __int48)(x), 48)",
  "__builtin_popcountc(x)=__builtin_popcount((unsigned char)(x))",
  "__builtin_popcounts(x)=__builtin_popcount((unsigned short)(x))",
  "__builtin_popcounti48(x)=__builtin_popcountg((unsigned __int48)(x))",
  "__builtin_parityc(x)=__builtin_parity((unsigned char)(x))",
  "__builtin_paritys(x)=__builtin_parity((unsigned short)(x))",
  "__builtin_parityi48(x)=__builtin_parityg((unsigned __int48)(x))",
  "__builtin_ffsc(x)=__builtin_ffs((unsigned char)(x))",
  "__builtin_ffss(x)=__builtin_ffs((unsigned short)(x))",
  "__builtin_ffsi48(x)=__builtin_ffsll((long long)(unsigned __int48)(x))",
  "__builtin_clrsbc(x)=(__builtin_clrsb((signed char)(x)) - 16)",
  "__builtin_clrsbs(x)=(__builtin_clrsb((short)(x)) - 8)",
  "__builtin_clrsbi48(x)=(__builtin_clrsbll((long long)(__int48)(x)) - 16)",
  "__builtin_bswap24(x)=((unsigned int)(__builtin_bswap32((unsigned long)(unsigned int)(x)) >> 8))",
  "__builtin_bswap48(x)=((unsigned __int48)(__builtin_bswap64((unsigned long long)(unsigned __int48)(x)) >> 16))",
  "__builtin_rotateleft8(x,n)=__builtin_stdc_rotate_left((unsigned char)(x), (n))",
  "__builtin_rotateleft16(x,n)=__builtin_stdc_rotate_left((unsigned short)(x), (n))",
  "__builtin_rotateleft24(x,n)=__builtin_stdc_rotate_left((unsigned int)(x), (n))",
  "__builtin_rotateleft32(x,n)=__builtin_stdc_rotate_left((unsigned long)(x), (n))",
  "__builtin_rotateleft48(x,n)=__builtin_stdc_rotate_left((unsigned __int48)(x), (n))",
  "__builtin_rotateleft64(x,n)=__builtin_stdc_rotate_left((unsigned long long)(x), (n))",
  "__builtin_rotateright8(x,n)=__builtin_stdc_rotate_right((unsigned char)(x), (n))",
  "__builtin_rotateright16(x,n)=__builtin_stdc_rotate_right((unsigned short)(x), (n))",
  "__builtin_rotateright24(x,n)=__builtin_stdc_rotate_right((unsigned int)(x), (n))",
  "__builtin_rotateright32(x,n)=__builtin_stdc_rotate_right((unsigned long)(x), (n))",
  "__builtin_rotateright48(x,n)=__builtin_stdc_rotate_right((unsigned __int48)(x), (n))",
  "__builtin_rotateright64(x,n)=__builtin_stdc_rotate_right((unsigned long long)(x), (n))",
};

void
ez80_cpu_cpp_builtins (cpp_reader *pfile)
{
  cpp_define (pfile, "__ez80__");
  cpp_define (pfile, "__EZ80__");
  cpp_define (pfile, "__ADL__");
  builtin_define_std ("ez80");
  for (const char *m : ez80_clang_macros)
    cpp_define (pfile, m);
  for (const char *m : ez80_clang_builtins)
    cpp_define (pfile, m);

  /* The generic definitions round these to powers of two.  */
  cpp_undef (pfile, "__SIZEOF_POINTER__");
  cpp_define (pfile, "__SIZEOF_POINTER__=3");
  cpp_undef (pfile, "__BIGGEST_ALIGNMENT__");
  cpp_define (pfile, "__BIGGEST_ALIGNMENT__=1");
}
