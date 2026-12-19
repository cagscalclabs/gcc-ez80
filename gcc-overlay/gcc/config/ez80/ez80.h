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

/* Target definitions for the Zilog eZ80 (ADL mode) as used by the
   TI-84 Plus CE and the CEdev toolchain.

   Proof-of-concept port.  ABI follows CEdev's ez80-clang:
     - all arguments passed on the stack, each in a 3-byte slot,
       pushed right to left, popped by the caller;
     - char returned in A, short/int/pointer returned in HL;
     - IX is the frame pointer and the only call-preserved register;
     - C symbols get a leading underscore.  */

#ifndef GCC_EZ80_H
#define GCC_EZ80_H

/* We never link through the gcc driver; CEdev's makefile drives GNU ld.  */
#undef  STARTFILE_SPEC
#define STARTFILE_SPEC ""
#undef  ENDFILE_SPEC
#define ENDFILE_SPEC ""
#undef  LIB_SPEC
#define LIB_SPEC ""
#undef  LINK_SPEC
#define LINK_SPEC ""
#undef  ASM_SPEC
#define ASM_SPEC "-march=ez80+full"
/* Default to GNU C17, like ez80-clang (CEdev code relies on K&R-style
   "()" declarations, and "bool" not being a keyword).  */
#undef  CC1_SPEC
#define CC1_SPEC "%{!std=*:%{!ansi:-std=gnu17}}"

/* Predefined macros, including the ez80-clang ones CEdev's headers rely
   on (see ez80-c.cc).  */
#define TARGET_CPU_CPP_BUILTINS() ez80_cpu_cpp_builtins (pfile)

/* Storage layout.  */
#define BITS_BIG_ENDIAN 0
#define BYTES_BIG_ENDIAN 0
#define WORDS_BIG_ENDIAN 0

#define UNITS_PER_WORD 3
#define BITS_PER_WORD 24
#define MAX_FIXED_MODE_SIZE 64
#define POINTER_SIZE 24
#define Pmode PSImode
#define FUNCTION_MODE QImode
#define CASE_VECTOR_MODE PSImode

#define PARM_BOUNDARY 8
#define STACK_BOUNDARY 8
#define FUNCTION_BOUNDARY 8
#define BIGGEST_ALIGNMENT 16
/* SP has no alignment; alloca aligns it with "res 0,l" after subtracting.
   STACK_DYNAMIC_OFFSET is 0 (no accumulated outgoing args).  */
#define STACK_DYNAMIC_ALIGN_DOWN 1
#define EMPTY_FIELD_BOUNDARY 8
#define STRUCTURE_SIZE_BOUNDARY 8
#define STRICT_ALIGNMENT 0
#define PCC_BITFIELD_TYPE_MATTERS 0
#define SLOW_BYTE_ACCESS 0
#define MOVE_MAX 3
#define LOAD_EXTEND_OP(MEM) UNKNOWN
#define SHORT_IMMEDIATES_SIGN_EXTEND 0

#define CHAR_TYPE_SIZE 8
#define SHORT_TYPE_SIZE 16
#define INT_TYPE_SIZE 24
#define LONG_TYPE_SIZE 32
#define LONG_LONG_TYPE_SIZE 64
#define DEFAULT_SIGNED_CHAR 1

#undef  SIZE_TYPE
#define SIZE_TYPE "unsigned int"
#undef  PTRDIFF_TYPE
#define PTRDIFF_TYPE "int"
#undef  WCHAR_TYPE
#define WCHAR_TYPE "short int"
#undef  WCHAR_TYPE_SIZE
#define WCHAR_TYPE_SIZE 16
/* As ez80-clang: the fast types are no wider than they need to be.  */
#undef  INT_FAST8_TYPE
#define INT_FAST8_TYPE "signed char"
#undef  UINT_FAST8_TYPE
#define UINT_FAST8_TYPE "unsigned char"
#undef  INT_FAST16_TYPE
#define INT_FAST16_TYPE "short int"
#undef  UINT_FAST16_TYPE
#define UINT_FAST16_TYPE "short unsigned int"
#undef  WINT_TYPE
#define WINT_TYPE "int"
#undef  INTPTR_TYPE
#define INTPTR_TYPE "int"
#undef  UINTPTR_TYPE
#define UINTPTR_TYPE "unsigned int"

/* Registers.
   QImode values live in A or in the low byte (L, E, C) of a pair.
   HImode/PSImode values live in HL, DE, BC or IY.
   Wider values occupy consecutive registers, matching the CEdev ABI:
     SImode/SFmode   E:UHL         (HL, DE)
     PDImode         UDE:UHL       (HL, DE)  or  UIY:UBC  (BC, IY)
     DImode/DFmode   BC:UDE:UHL    (HL, DE, BC)  */
#define EZ80_A	 0
#define EZ80_HL	 1
#define EZ80_DE	 2
#define EZ80_BC	 3
#define EZ80_IY	 4
#define EZ80_IX	 5
#define EZ80_SP	 6
#define EZ80_AP	 7	/* Fake argument pointer.  */
#define EZ80_FP	 8	/* Fake (soft) frame pointer.  */
#define FIRST_PSEUDO_REGISTER 9

#define REGISTER_NAMES \
  { "a", "hl", "de", "bc", "iy", "ix", "sp", "?ap", "?fp" }

/* Byte and alternate names, for inline-asm clobber lists ("a", "e", ...).  */
#define ADDITIONAL_REGISTER_NAMES				\
  { { "af", EZ80_A }, { "f", EZ80_A },				\
    { "h", EZ80_HL }, { "l", EZ80_HL }, { "uhl", EZ80_HL },	\
    { "d", EZ80_DE }, { "e", EZ80_DE }, { "ude", EZ80_DE },	\
    { "b", EZ80_BC }, { "c", EZ80_BC }, { "ubc", EZ80_BC },	\
    { "iyh", EZ80_IY }, { "iyl", EZ80_IY },			\
    { "ixh", EZ80_IX }, { "ixl", EZ80_IX } }

#define FIXED_REGISTERS     { 0, 0, 0, 0, 0, 1, 1, 1, 1 }
#define CALL_USED_REGISTERS { 1, 1, 1, 1, 1, 0, 1, 1, 1 }

#define REG_ALLOC_ORDER { EZ80_A, EZ80_HL, EZ80_DE, EZ80_BC, EZ80_IY, \
			  EZ80_IX, EZ80_SP, EZ80_AP, EZ80_FP }

enum reg_class
{
  NO_REGS,
  A_REG,
  BC_REG,
  DE_REG,
  HL_REG,
  IY_REG,
  BCDE_REGS,
  HLDE_REGS,
  PAIR_REGS,
  QI_REGS,
  WIDE_REGS,
  XY_REGS,
  IDX_PTR_REGS,
  PTR_REGS,
  GENERAL_REGS,
  ALL_REGS,
  LIM_REG_CLASSES
};

#define N_REG_CLASSES LIM_REG_CLASSES

#define REG_CLASS_NAMES \
  { "NO_REGS", "A_REG", "BC_REG", "DE_REG", "HL_REG", "IY_REG", \
    "BCDE_REGS", "HLDE_REGS", "PAIR_REGS", "QI_REGS", "WIDE_REGS", "XY_REGS", \
    "IDX_PTR_REGS", "PTR_REGS", "GENERAL_REGS", "ALL_REGS" }

/* Bit N is hard register N:  A=0x001 HL=0x002 DE=0x004 BC=0x008 IY=0x010
   IX=0x020 SP=0x040 AP=0x080 FP=0x100.  */
#define REG_CLASS_CONTENTS \
{ { 0x000 },	/* NO_REGS */		\
  { 0x001 },	/* A_REG */		\
  { 0x008 },	/* BC_REG */		\
  { 0x004 },	/* DE_REG */		\
  { 0x002 },	/* HL_REG */		\
  { 0x010 },	/* IY_REG */		\
  { 0x00C },	/* BCDE_REGS */		\
  { 0x006 },	/* HLDE_REGS */		\
  { 0x00E },	/* PAIR_REGS */		\
  { 0x00F },	/* QI_REGS */		\
  { 0x01E },	/* WIDE_REGS */		\
  { 0x030 },	/* XY_REGS */		\
  { 0x1B0 },	/* IDX_PTR_REGS */	\
  { 0x1B2 },	/* PTR_REGS */		\
  { 0x1FF },	/* GENERAL_REGS */	\
  { 0x1FF } }	/* ALL_REGS */

#define REGNO_REG_CLASS(R)			\
  ((R) == EZ80_A ? A_REG			\
   : (R) == EZ80_BC ? BC_REG			\
   : (R) == EZ80_DE ? DE_REG			\
   : (R) == EZ80_HL ? HL_REG			\
   : (R) == EZ80_IY ? IY_REG			\
   : (R) == EZ80_IX ? XY_REGS			\
   : (R) == EZ80_SP ? GENERAL_REGS		\
   : PTR_REGS)

#define BASE_REG_CLASS PTR_REGS
#define INDEX_REG_CLASS NO_REGS

#define EZ80_BASE_HARD_P(R)					\
  ((R) == EZ80_HL || (R) == EZ80_IY || (R) == EZ80_IX		\
   || (R) == EZ80_AP || (R) == EZ80_FP)

#define REGNO_OK_FOR_BASE_P(NUM)				\
  (EZ80_BASE_HARD_P (NUM)					\
   || ((unsigned) (NUM) >= FIRST_PSEUDO_REGISTER && reg_renumber	\
       && reg_renumber[NUM] >= 0				\
       && EZ80_BASE_HARD_P ((unsigned) reg_renumber[NUM])))
#define REGNO_OK_FOR_INDEX_P(NUM) 0

/* Only IX/IY take a displacement, and values wider than 3 bytes are
   accessed as (ix+d)/(ix+d+3), so both need an index register.  A plain
   (reg) address may also use HL.  OUTER is PLUS for (base + disp).  */
#define MODE_CODE_BASE_REG_CLASS(MODE, AS, OUTER, INDEX)		\
  ((OUTER) == PLUS || GET_MODE_SIZE (MODE) > 3 ? IDX_PTR_REGS : PTR_REGS)
#define EZ80_HARD_REGNO(NUM)						\
  ((unsigned) (NUM) < FIRST_PSEUDO_REGISTER ? (int) (NUM)		\
   : reg_renumber ? reg_renumber[NUM] : -1)
#define REGNO_MODE_CODE_OK_FOR_BASE_P(NUM, MODE, AS, OUTER, INDEX)	\
  (REGNO_OK_FOR_BASE_P (NUM)						\
   && (((OUTER) != PLUS && GET_MODE_SIZE (MODE) <= 3)			\
       || EZ80_HARD_REGNO (NUM) != EZ80_HL))

#define MAX_REGS_PER_ADDRESS 1

/* Frame layout.  */
#define STACK_GROWS_DOWNWARD 1
#define FRAME_GROWS_DOWNWARD 1
#define FIRST_PARM_OFFSET(F) 0
#define STACK_POINTER_REGNUM EZ80_SP
#define FRAME_POINTER_REGNUM EZ80_FP
#define HARD_FRAME_POINTER_REGNUM EZ80_IX
#define ARG_POINTER_REGNUM EZ80_AP

#define ELIMINABLE_REGS					\
{ { ARG_POINTER_REGNUM,   HARD_FRAME_POINTER_REGNUM },	\
  { FRAME_POINTER_REGNUM, HARD_FRAME_POINTER_REGNUM } }

#define INITIAL_ELIMINATION_OFFSET(FROM, TO, OFFSET)		\
  (OFFSET) = ez80_initial_elimination_offset ((FROM), (TO))

/* The epilogue's `ld sp, ix' discards pending argument pops, but only in
   functions that set up IX.  Functions with locals always do; otherwise
   (ez80_frame_needed_p may still say no) the pops must be emitted.  */
#define EXIT_IGNORE_STACK (maybe_ne (get_frame_size (), 0) || cfun->calls_alloca)

/* Arguments are pushed; each push occupies a 3-byte slot.  */
#define PUSH_ROUNDING(BYTES) ez80_push_rounding (BYTES)
#define ACCUMULATE_OUTGOING_ARGS 0

/* Evaluate call arguments first to last, as ez80-clang does.  The order
   is unspecified in C, but CEdev code relies on clang's: for example
   f(randInt(..), randInt(..)) in the graphx sprites_moving example.  GCC
   would otherwise go last to first because arguments are pushed.  This
   only changes gimplification order; the push order (the ABI) is
   unaffected.  */
#define PUSH_ARGS_REVERSED 0

#define CUMULATIVE_ARGS int
#define INIT_CUMULATIVE_ARGS(CUM, FNTYPE, LIBNAME, FNDECL, N_NAMED_ARGS) \
  ((CUM) = 0)
#define FUNCTION_ARG_REGNO_P(R) 0

#define INCOMING_RETURN_ADDR_RTX \
  gen_rtx_MEM (Pmode, stack_pointer_rtx)

#define FUNCTION_PROFILER(FILE, LABELNO) gcc_unreachable ()
#define TRAMPOLINE_SIZE 0
#define TRAMPOLINE_ALIGNMENT 8

/* Costs.  */
#define BRANCH_COST(SPEED_P, PREDICTABLE_P) 1
#define NO_FUNCTION_CSE 1
#define CLZ_DEFINED_VALUE_AT_ZERO(MODE, VALUE) 0

/* Assembler output (GNU as, z80-none-elf, -march=ez80+full).  */
#define ASM_COMMENT_START ";"
#define ASM_APP_ON ""
#define ASM_APP_OFF ""
#undef  TEXT_SECTION_ASM_OP
#define TEXT_SECTION_ASM_OP "\t.section\t.text,\"ax\",@progbits"
#undef  DATA_SECTION_ASM_OP
#define DATA_SECTION_ASM_OP "\t.section\t.data,\"aw\",@progbits"
#undef  BSS_SECTION_ASM_OP
#define BSS_SECTION_ASM_OP "\t.section\t.bss,\"aw\",@nobits"
#define GLOBAL_ASM_OP "\t.globl\t"
#undef  USER_LABEL_PREFIX
#define USER_LABEL_PREFIX "_"
#define ASM_OUTPUT_ALIGN(STREAM, LOG)				\
  do { if ((LOG) != 0)						\
	 fprintf ((STREAM), "\t.balign\t%d\n", 1 << (LOG)); } while (0)
#define ASM_OUTPUT_ADDR_VEC_ELT(STREAM, VALUE)			\
  fprintf ((STREAM), "\td24\t.L%d\n", (VALUE))
#define ASM_OUTPUT_ADDR_DIFF_ELT(STREAM, BODY, VALUE, REL)	\
  fprintf ((STREAM), "\td24\t.L%d-.L%d\n", (VALUE), (REL))

/* The z80 assembler mis-parses escapes inside .string/.ascii, so all
   string data is emitted as plain byte lists.  */
#undef  ASM_OUTPUT_ASCII
#define ASM_OUTPUT_ASCII(FILE, STR, LEN) ez80_output_ascii ((FILE), (STR), (LEN))
#undef  ASM_OUTPUT_LIMITED_STRING

#define PREFERRED_DEBUGGING_TYPE NO_DEBUG
#undef  DWARF2_DEBUGGING_INFO
#undef  DWARF2_ASM_LINE_DEBUG_INFO

#define HAS_LONG_COND_BRANCH true
#define HAS_LONG_UNCOND_BRANCH true

struct GTY(()) machine_function
{
  /* Set once the prologue has decided whether IX needs setting up.  */
  int needs_frame;
};


/* The CEdev bit-count helpers return the operand width for zero.  */
#define CLZ_DEFINED_VALUE_AT_ZERO(MODE, VALUE) \
  ((VALUE) = GET_MODE_BITSIZE (MODE), 2)
#define CTZ_DEFINED_VALUE_AT_ZERO(MODE, VALUE) \
  ((VALUE) = GET_MODE_BITSIZE (MODE), 2)

/* ez80-clang ABI: only bit 0 of a bool argument or return value is
   defined (it returns true as -1).  Used by patches/bool-lsb-abi.patch.  */
#define BOOL_ONLY_LSB_DEFINED 1

#define ADJUST_INSN_LENGTH(INSN, LENGTH) \
  ((LENGTH) = ez80_adjust_insn_length (INSN, LENGTH))

#define FINAL_PRESCAN_INSN(INSN, OPVEC, NOPERANDS) \
  ez80_final_prescan_insn (INSN, OPVEC, NOPERANDS)

#endif /* GCC_EZ80_H */
