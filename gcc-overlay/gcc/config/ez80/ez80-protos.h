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

/* Prototypes for ez80.cc functions used in the md file & elsewhere.  */

extern void ez80_expand_prologue (void);
extern void ez80_expand_epilogue (void);
extern int ez80_initial_elimination_offset (int, int);
extern poly_int64 ez80_push_rounding (poly_int64);
extern void ez80_output_ascii (FILE *, const char *, int);
#ifdef RTX_CODE
extern const char *ez80_output_movqi (rtx *);
extern const char *ez80_output_movwide (rtx *, machine_mode);
extern const char *ez80_output_cbranch (rtx_insn *, rtx *, machine_mode);
extern const char *ez80_output_addpsi (rtx_insn *, rtx *);
extern const char *ez80_output_jump (rtx_insn *, rtx);
extern const char *ez80_output_epilogue (void);
extern const char *ez80_output_prologue (rtx);
extern const char *ez80_output_sp_adjust (rtx *);
extern const char *ez80_output_movsi (rtx *);
extern const char *ez80_output_and_const (rtx *);
extern void ez80_load_abc (rtx);
extern void ez80_store_abc (rtx);
extern const char *ez80_output_cbranchsi (rtx_insn *, rtx *);
extern void ez80_expand_cbranch (machine_mode, rtx *);
extern bool ez80_legitimate_mem_p (rtx, bool);
extern bool ez80_absolute_mem_p (rtx);
extern bool ez80_push_mem_p (rtx);
extern bool ez80_simple_mem_p (rtx);
extern bool ez80_bcde_reg_p (rtx);
extern int ez80_branch_len (rtx_insn *, rtx);
#endif
