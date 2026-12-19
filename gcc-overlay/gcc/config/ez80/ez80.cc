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

/* Target code for the Zilog eZ80 (ADL mode), CEdev ABI.
   Proof-of-concept port.  */

#define IN_TARGET_CODE 1

#include "config.h"
#include "system.h"
#include "coretypes.h"
#include "backend.h"
#include "target.h"
#include "rtl.h"
#include "tree.h"
#include "stringpool.h"
#include "attribs.h"
#include "df.h"
#include "regs.h"
#include "memmodel.h"
#include "emit-rtl.h"
#include "diagnostic-core.h"
#include "output.h"
#include "stor-layout.h"
#include "varasm.h"
#include "calls.h"
#include "expr.h"
#include "builtins.h"
#include "explow.h"
#include "insn-config.h"
#include "recog.h"
#include "predict.h"
#include "insn-attr.h"
#include "function.h"
#include "optabs.h"
#include "gimple.h"
#include "gimplify.h"
#include "fold-const.h"
#include "langhooks.h"
#include "tree-ssa-alias.h"
#include "targhooks.h"
#include "function-abi.h"
#include "rtl-iter.h"
#include "opts.h"

/* This file should be included last.  */
#include "target-def.h"

/* Register names by mode.  */
static const char *const ez80_qi_names[FIRST_PSEUDO_REGISTER]
  = { "a", "l", "e", "c", "iyl", "ixl", "?", "?", "?" };
static const char *const ez80_hi_names[FIRST_PSEUDO_REGISTER]
  = { "?", "h", "d", "b", "iyh", "ixh", "?", "?", "?" };
static const char *const ez80_wide_names[FIRST_PSEUDO_REGISTER]
  = { "af", "hl", "de", "bc", "iy", "ix", "sp", "?ap", "?fp" };

/* Size of a value in bytes, for modes we keep in one register.  */
static inline bool
ez80_fits_one_reg (machine_mode mode)
{
  return GET_MODE_SIZE (mode) <= 3;
}

/* ---------------------------------------------------------------------- */
/* Registers.                                                              */

static unsigned int
ez80_hard_regno_nregs (unsigned int, machine_mode mode)
{
  return CEIL (GET_MODE_SIZE (mode), 3);
}

static bool
ez80_hard_regno_mode_ok (unsigned int regno, machine_mode mode)
{
  switch (regno)
    {
    case EZ80_A:
      return mode == QImode;
    case EZ80_HL:
      /* The CEdev ABI register groups starting at HL:
	   long/float      E:UHL
	   __int48         UDE:UHL
	   long long/long double  BC:UDE:UHL  */
      if (mode == SImode || mode == SFmode || mode == PDImode
	  || mode == DImode || mode == DFmode)
	return true;
      return mode == QImode || mode == HImode || mode == PSImode;
    case EZ80_BC:
      /* UIY:UBC, the second operand of the __int48 helpers.  */
      if (mode == PDImode)
	return true;
      /* Fall through.  */
    case EZ80_DE:
      return mode == QImode || mode == HImode || mode == PSImode;
    case EZ80_IY:
    case EZ80_IX:
      return mode == HImode || mode == PSImode;
    default:
      return mode == PSImode;
    }
}

static bool
ez80_modes_tieable_p (machine_mode m1, machine_mode m2)
{
  if (m1 == m2)
    return true;
  if ((m1 == HImode || m1 == PSImode) && (m2 == HImode || m2 == PSImode))
    return true;
  if ((m1 == SImode || m1 == SFmode) && (m2 == SImode || m2 == SFmode))
    return true;
  return ((m1 == DImode || m1 == DFmode) && (m2 == DImode || m2 == DFmode));
}

/* The 24- and 48-bit partial integer modes are real types here
   (int and __int48).  */
static bool
ez80_scalar_mode_supported_p (scalar_mode mode)
{
  if (mode == PSImode || mode == PDImode)
    return true;
  return default_scalar_mode_supported_p (mode);
}

/* Highest byte offset touched when accessing a MODE value at (base + d):
   values are moved 3 bytes at a time, and the last 2 bytes of a 64-bit
   value are stored a byte at a time.  */
static int
ez80_last_byte_offset (machine_mode mode)
{
  switch (GET_MODE_SIZE (mode))
    {
    case 2: return 1;	/* HImode stores write d, d+1.  */
    case 4: return 3;	/* E at d+3.  */
    case 6: return 3;	/* Second 24-bit word at d+3.  */
    case 8: return 7;	/* C at d+6, B at d+7.  */
    default: return 0;
    }
}

static bool
ez80_class_likely_spilled_p (reg_class_t rclass)
{
  return rclass != GENERAL_REGS && rclass != ALL_REGS
	 && rclass != WIDE_REGS && rclass != QI_REGS && rclass != PTR_REGS;
}

static bool
ez80_small_register_classes_for_mode_p (machine_mode)
{
  return true;
}

/* ---------------------------------------------------------------------- */
/* Addressing.                                                             */

/* Is REG usable as a base?  OUTER is MEM for (reg) and PLUS for
   (reg + disp); only IX/IY take a displacement.  */
static bool
ez80_base_reg_ok_p (rtx reg, bool strict, bool with_disp)
{
  if (!REG_P (reg))
    return false;
  unsigned regno = REGNO (reg);
  if (!HARD_REGISTER_NUM_P (regno))
    {
      /* Once the allocator has picked a register for the pseudo, judge
	 the address by that register even in non-strict mode: only IX
	 and IY take a displacement, and LRA's base register class cannot
	 express that, so it relies on us rejecting (HL + d) here.  */
      int hard = reg_renumber ? reg_renumber[regno] : -1;
      if (hard < 0)
	return !strict;
      regno = hard;
    }
  if (regno == EZ80_IX || regno == EZ80_IY
      || regno == EZ80_AP || regno == EZ80_FP)
    return true;
  if (regno == EZ80_HL && !with_disp)
    return true;
  return false;
}

bool
ez80_absolute_address_p (rtx x)
{
  return (GET_CODE (x) == SYMBOL_REF || GET_CODE (x) == LABEL_REF
	  || GET_CODE (x) == CONST || CONST_INT_P (x));
}

static bool
ez80_push_address_p (rtx x)
{
  if (GET_CODE (x) == PRE_DEC)
    return REG_P (XEXP (x, 0)) && REGNO (XEXP (x, 0)) == EZ80_SP;
  if (GET_CODE (x) == PRE_MODIFY)
    return REG_P (XEXP (x, 0)) && REGNO (XEXP (x, 0)) == EZ80_SP;
  return false;
}

static bool
ez80_legitimate_address_p (machine_mode mode, rtx x, bool strict,
			   code_helper = ERROR_MARK)
{
  int size = GET_MODE_SIZE (mode);
  if (size <= 0)
    size = 1;

  /* Multi-register values (SImode, E:UHL) are accessed as a 24-bit
     part and a byte at +3, which needs an index register.  */
  bool wide = size > 3;
  if (REG_P (x))
    return ez80_base_reg_ok_p (x, strict, wide);
  if (GET_CODE (x) == PLUS
      && CONST_INT_P (XEXP (x, 1))
      && ez80_base_reg_ok_p (XEXP (x, 0), strict, true))
    {
      HOST_WIDE_INT d = INTVAL (XEXP (x, 1));
      /* The fake pointers are eliminated to IX + offset later; let the
	 eliminated form be checked then.  */
      unsigned r = REGNO (XEXP (x, 0));
      if (r == EZ80_AP || r == EZ80_FP)
	return true;
      /* Frame slots beyond IX's 8-bit displacement are still legitimate:
	 final temporarily moves IX (ez80_final_prescan_insn).  Without this
	 LRA needs a spare register for every far slot and, in big frames,
	 loops spilling those address registers to more far slots.  */
      if (r == EZ80_IX)
	return IN_RANGE (d, -0x800000, 0x7fffff);
      return d >= -128 && d + ez80_last_byte_offset (mode) <= 127;
    }
  if (ez80_absolute_address_p (x))
    return !wide;
  if (ez80_push_address_p (x))
    return true;
  return false;
}

/* MEM with (hl), (ix+d) or (iy+d) addressing (or something the register
   allocator will turn into one).  */
static bool ez80_simple_mem_1 (rtx, bool);

bool
ez80_simple_mem_p (rtx op)
{
  return ez80_simple_mem_1 (op, true);
}

/* Like ez80_simple_mem_p, but (ix+d) must be directly encodable.  For
   jump insns, where final cannot restore IX after the branch.  */
bool
ez80_near_mem_p (rtx op)
{
  return ez80_simple_mem_1 (op, false);
}

static bool
ez80_simple_mem_1 (rtx op, bool far_ok)
{
  if (!MEM_P (op))
    return false;
  rtx x = XEXP (op, 0);
  if (ez80_absolute_address_p (x) || ez80_push_address_p (x))
    return false;
  if (REG_P (x))
    {
      unsigned r = REGNO (x);
      if (!HARD_REGISTER_NUM_P (r))
	{
	  int hard = reg_renumber ? reg_renumber[r] : -1;
	  if (hard < 0)
	    return true;
	  r = hard;
	}
      if (r == EZ80_HL && GET_MODE_SIZE (GET_MODE (op)) > 3)
	return false;
      return r == EZ80_HL || r == EZ80_IX || r == EZ80_IY
	     || r == EZ80_AP || r == EZ80_FP;
    }
  if (GET_CODE (x) == PLUS && REG_P (XEXP (x, 0)) && CONST_INT_P (XEXP (x, 1)))
    {
      unsigned r = REGNO (XEXP (x, 0));
      HOST_WIDE_INT d = INTVAL (XEXP (x, 1));
      if (!HARD_REGISTER_NUM_P (r) && reg_renumber && reg_renumber[r] >= 0)
	r = reg_renumber[r];
      if (r == EZ80_AP || r == EZ80_FP)
	return true;
      if (HARD_REGISTER_NUM_P (r) && r != EZ80_IX && r != EZ80_IY)
	return false;
      if (far_ok && r == EZ80_IX)
	return true;
      return d >= -128 && d + ez80_last_byte_offset (GET_MODE (op)) <= 127;
    }
  return false;
}

bool
ez80_push_mem_p (rtx op)
{
  return MEM_P (op) && ez80_push_address_p (XEXP (op, 0));
}

bool
ez80_absolute_mem_p (rtx op)
{
  return MEM_P (op) && ez80_absolute_address_p (XEXP (op, 0));
}

bool
ez80_legitimate_mem_p (rtx op, bool strict)
{
  return MEM_P (op)
	 && ez80_legitimate_address_p (GET_MODE (op), XEXP (op, 0), strict);
}

/* ---------------------------------------------------------------------- */
/* Calling convention.                                                     */

static rtx
ez80_function_arg (cumulative_args_t, const function_arg_info &)
{
  return NULL_RTX;
}

static void
ez80_function_arg_advance (cumulative_args_t, const function_arg_info &)
{
}

static unsigned int
ez80_function_arg_round_boundary (machine_mode, const_tree)
{
  return 24;
}

static rtx
ez80_function_value (const_tree valtype, const_tree, bool)
{
  machine_mode mode = TYPE_MODE (valtype);
  return gen_rtx_REG (mode, mode == QImode ? EZ80_A : EZ80_HL);
}

static rtx
ez80_libcall_value (machine_mode mode, const_rtx)
{
  return gen_rtx_REG (mode, mode == QImode ? EZ80_A : EZ80_HL);
}

static bool
ez80_function_value_regno_p (const unsigned int regno)
{
  return regno == EZ80_A || regno == EZ80_HL;
}

/* As ez80-clang: every struct, union and complex value is returned
   through a hidden pointer; scalars of up to 8 bytes come back in
   registers.  */
static bool
ez80_return_in_memory (const_tree type, const_tree)
{
  HOST_WIDE_INT size = int_size_in_bytes (type);
  if (AGGREGATE_TYPE_P (type) || TREE_CODE (type) == COMPLEX_TYPE
      || size < 0)
    return true;
  return size > 8;
}

/* va_arg: arguments occupy whole 3-byte stack slots, so the pointer
   advances by the argument size rounded up to a multiple of 3 (the
   generic code only rounds to PARM_BOUNDARY).  */
static tree
ez80_gimplify_va_arg_expr (tree valist, tree type, gimple_seq *pre_p,
			   gimple_seq *)
{
  /* Variable-sized types are passed by invisible reference.  */
  bool indirect = pass_va_arg_by_reference (type);
  tree ptype = build_pointer_type (type);
  HOST_WIDE_INT size = indirect ? UNITS_PER_WORD : int_size_in_bytes (type);
  gcc_assert (size >= 0);
  HOST_WIDE_INT rsize = (size + 2) / 3 * 3;
  tree ap = get_initialized_tmp_var (valist, pre_p, NULL);
  tree next = fold_build_pointer_plus_hwi (ap, rsize);
  gimplify_assign (unshare_expr (valist), next, pre_p);
  tree addr = fold_convert (indirect ? build_pointer_type (ptype) : ptype, ap);
  if (indirect)
    addr = build_va_arg_indirect_ref (addr);
  return build_va_arg_indirect_ref (addr);
}

poly_int64
ez80_push_rounding (poly_int64 bytes)
{
  HOST_WIDE_INT n = bytes.to_constant ();
  return (n + 2) / 3 * 3;
}

/* ---------------------------------------------------------------------- */
/* Frame.                                                                  */

int
ez80_initial_elimination_offset (int from, int)
{
  if (from == ARG_POINTER_REGNUM)
    return 6;	/* Saved IX + return address.  */
  return 0;
}

static bool
ez80_frame_needed_p (void)
{
  if (get_frame_size () > 0 || cfun->calls_alloca)
    return true;
  /* We are called while the prologue sequence is being built, so look
     at the function body via the topmost sequence.  */
  bool found = false;
  push_topmost_sequence ();
  for (rtx_insn *insn = get_insns (); insn && !found; insn = NEXT_INSN (insn))
    if (NONDEBUG_INSN_P (insn)
	&& reg_mentioned_p (hard_frame_pointer_rtx, PATTERN (insn)))
      found = true;
  pop_topmost_sequence ();
  return found;
}

void
ez80_expand_prologue (void)
{
  cfun->machine->needs_frame = ez80_frame_needed_p ();
  if (!cfun->machine->needs_frame)
    return;
  HOST_WIDE_INT size = get_frame_size ();
  emit_insn (gen_ez80_prologue (gen_int_mode (size, PSImode)));
}

void
ez80_expand_epilogue (void)
{
  emit_jump_insn (gen_ez80_return ());
}

static bool
ez80_use_frameset_p (void)
{
  if (ez80_use_frameset >= 0)
    return ez80_use_frameset;
  return optimize_function_for_size_p (cfun);
}

const char *
ez80_output_prologue (rtx size_rtx)
{
  HOST_WIDE_INT size = INTVAL (size_rtx);
  rtx ops[1];
  ops[0] = GEN_INT (-size);

  if (ez80_use_frameset_p ())
    {
      if (size == 0)
	return "call\t__frameset0";
      output_asm_insn ("ld\thl, %0", ops);
      return "call\t__frameset";
    }
  output_asm_insn ("push\tix", ops);
  output_asm_insn ("ld\tix, 0", ops);
  output_asm_insn ("add\tix, sp", ops);
  if (size == 0)
    return "";
  if (size <= 9)
    {
      /* Small frames: push junk, 3 bytes at a time.  */
      HOST_WIDE_INT n = size;
      while (n >= 3)
	{
	  output_asm_insn ("push\thl", ops);
	  n -= 3;
	}
      while (n-- > 0)
	output_asm_insn ("dec\tsp", ops);
      return "";
    }
  output_asm_insn ("ld\thl, %0", ops);
  output_asm_insn ("add\thl, sp", ops);
  return "ld\tsp, hl";
}

const char *
ez80_output_epilogue (void)
{
  if (!cfun->machine->needs_frame)
    return "ret";
  if (get_frame_size () > 0 || !crtl->is_leaf || cfun->calls_alloca)
    return "ld\tsp, ix\n\tpop\tix\n\tret";
  return "pop\tix\n\tret";
}

static struct machine_function *
ez80_init_machine_status (void)
{
  return ggc_cleared_alloc<machine_function> ();
}

/* Optimization flags this target cannot use or gains nothing from.  Run
   from TARGET_OPTION_OVERRIDE and again from
   TARGET_OVERRIDE_OPTIONS_AFTER_CHANGE, since #pragma GCC optimize and
   __attribute__((optimize)) recompute the -O defaults per function and
   would otherwise turn these back on (store merging then hangs).  */
static void
ez80_override_options_after_change (void)
{
  /* There is no unwinder; avoid emitting tables nobody reads.  */
  flag_asynchronous_unwind_tables = 0;
  flag_unwind_tables = 0;
  /* IX is always the frame pointer.  Saying so lets GCC drop argument
     pops that are pending at the end of a function, since the epilogue
     restores SP from IX anyway.  */
  flag_omit_frame_pointer = 0;
  /* No vector unit, and the generic "vectors in a word" code assumes a
     power-of-two word size.  */
  flag_tree_loop_vectorize = 0;
  flag_tree_slp_vectorize = 0;
  /* Store merging assumes power-of-two word sizes (and loops forever
     with 24-bit words).  */
  flag_store_merging = 0;
  /* The pipeline description in ez80.md is a placeholder (see there); an
     in-order CPU without overlap gains nothing from scheduling, and the
     pre-allocation scheduler raises register pressure.  */
  if (!OPTION_SET_P (flag_schedule_insns))
    flag_schedule_insns = 0;
  if (!OPTION_SET_P (flag_schedule_insns_after_reload))
    flag_schedule_insns_after_reload = 0;
  /* lower-subreg splits __int48 into two 3-byte words and then cannot
     handle 2-byte subregs that straddle them (unions of int48_t and
     uint16_t[3]).  Wide values live in fixed helper registers anyway.  */
  flag_split_wide_types = 0;
  flag_split_wide_types_early = 0;
}

static void
ez80_option_override (void)
{
  init_machine_status = ez80_init_machine_status;
  ez80_override_options_after_change ();
  /* No debug info is emitted for this target.  CEdev's `make debug' asks
     for DWARF (-gdwarf-5 -g3); warn and build without it instead of
     failing.  (A bare -g already gets the generic warning.)  */
  if (write_symbols != NO_DEBUG)
    {
      warning (0, "debug information is not supported for this target; "
		  "ignoring %<-g%> options");
      write_symbols = NO_DEBUG;
      debug_info_level = DINFO_LEVEL_NONE;
    }

  /* -mllvm <arg> is an ez80-clang backend option that CEdev projects put
     in CFLAGS (e.g. -mllvm -inline-threshold=100).  Accept it and warn.  */
  if (ez80_mllvm_arg)
    warning (0, "%<-mllvm %s%> is an ez80-clang option; ignoring it",
	     ez80_mllvm_arg);
}

/* ---------------------------------------------------------------------- */
/* Output.                                                                 */

static void
ez80_print_operand_address (FILE *file, machine_mode, rtx x)
{
  switch (GET_CODE (x))
    {
    case REG:
      if (REGNO (x) == EZ80_IX || REGNO (x) == EZ80_IY)
	fprintf (file, "(%s + 0)", reg_names[REGNO (x)]);
      else
	fprintf (file, "(%s)", reg_names[REGNO (x)]);
      break;
    case PLUS:
      {
	HOST_WIDE_INT d = INTVAL (XEXP (x, 1));
	fprintf (file, "(%s %c " HOST_WIDE_INT_PRINT_DEC ")",
		 reg_names[REGNO (XEXP (x, 0))], d < 0 ? '-' : '+',
		 d < 0 ? -d : d);
	break;
      }
    default:
      fputc ('(', file);
      output_addr_const (file, x);
      fputc (')', file);
      break;
    }
}

/* Codes:
     L  low byte register name (c, e, l, iyl)
     H  high byte register name (b, d, h, iyh)
     W  pair name, whatever the mode
     D  memory operand displaced by +1 (second byte of a HImode store)
     T, S, U  memory operand displaced by +3, +6, +7  */
static void
ez80_print_operand (FILE *file, rtx x, int code)
{
  switch (GET_CODE (x))
    {
    case REG:
      {
	unsigned r = REGNO (x);
	if (code == 'L')
	  fputs (ez80_qi_names[r], file);
	else if (code == 'H')
	  fputs (ez80_hi_names[r], file);
	else if (code == 'W')
	  fputs (ez80_wide_names[r], file);
	else if (GET_MODE (x) == QImode)
	  fputs (ez80_qi_names[r], file);
	else
	  fputs (ez80_wide_names[r], file);
	return;
      }
    case MEM:
      {
	rtx addr = XEXP (x, 0);
	if (code == 'D')
	  addr = plus_constant (Pmode, addr, 1);
	else if (code == 'T')
	  addr = plus_constant (Pmode, addr, 3);
	else if (code == 'S')
	  addr = plus_constant (Pmode, addr, 6);
	else if (code == 'U')
	  addr = plus_constant (Pmode, addr, 7);
	ez80_print_operand_address (file, GET_MODE (x), addr);
	return;
      }
    case CONST_INT:
      if (code == 'L')
	fprintf (file, "%d", (int) (INTVAL (x) & 0xff));
      else if (code == 'H')
	fprintf (file, "%d", (int) ((INTVAL (x) >> 8) & 0xff));
      else
	fprintf (file, HOST_WIDE_INT_PRINT_DEC, INTVAL (x));
      return;
    default:
      output_addr_const (file, x);
      return;
    }
}

const char *
ez80_output_movqi (rtx *ops)
{
  if (REG_P (ops[0]) && REG_P (ops[1]) && REGNO (ops[0]) == REGNO (ops[1]))
    return "";
  if (MEM_P (ops[0]) && ez80_absolute_mem_p (ops[0]))
    return "ld\t%0, a";
  if (MEM_P (ops[1]) && ez80_absolute_mem_p (ops[1]))
    return "ld\ta, %1";
  if (REG_P (ops[0]) && REGNO (ops[0]) == EZ80_A
      && CONST_INT_P (ops[1]) && INTVAL (ops[1]) == 0)
    return "xor\ta, a";
  return "ld\t%0, %1";
}

static bool
ez80_xy_reg_p (rtx x)
{
  return REG_P (x) && (REGNO (x) == EZ80_IX || REGNO (x) == EZ80_IY);
}

const char *
ez80_output_movwide (rtx *ops, machine_mode mode)
{
  rtx dst = ops[0], src = ops[1];

  if (REG_P (dst) && REG_P (src))
    {
      if (REGNO (dst) == REGNO (src))
	return "";
      if (ez80_xy_reg_p (src))
	return "lea\t%0, %1 + 0";
      return "push\t%1\n\tpop\t%0";
    }
  if (REG_P (dst) && (CONST_INT_P (src) || CONSTANT_P (src)))
    {
      if (CONST_INT_P (src) && INTVAL (src) == 0 && REGNO (dst) == EZ80_HL)
	return "or\ta, a\n\tsbc\thl, hl";
      return "ld\t%0, %1";
    }
  if (REG_P (dst))
    return "ld\t%0, %1";

  /* Store.  */
  if (mode == HImode)
    {
      rtx addr = XEXP (dst, 0);
      if (REG_P (addr) && REGNO (addr) == EZ80_HL)
	return "ld\t(hl), %L1\n\tinc\thl\n\tld\t(hl), %H1\n\tdec\thl";
      return "ld\t%0, %L1\n\tld\t%D0, %H1";
    }
  return "ld\t%0, %1";
}

/* The target bit pattern of a scalar constant X of mode MODE (integer or
   float), as a 64-bit integer.  */
static unsigned HOST_WIDE_INT
ez80_const_bits (rtx x, machine_mode mode)
{
  if (CONST_INT_P (x))
    return UINTVAL (x);
  gcc_assert (CONST_DOUBLE_P (x));
  long l[2];
  if (mode == SFmode)
    {
      REAL_VALUE_TO_TARGET_SINGLE (*CONST_DOUBLE_REAL_VALUE (x), l[0]);
      return (unsigned HOST_WIDE_INT) (l[0] & 0xffffffff);
    }
  REAL_VALUE_TO_TARGET_DOUBLE (*CONST_DOUBLE_REAL_VALUE (x), l);
  return ((unsigned HOST_WIDE_INT) (l[0] & 0xffffffff)
	  | ((unsigned HOST_WIDE_INT) (l[1] & 0xffffffff) << 32));
}

const char *
ez80_output_movsi (rtx *ops)
{
  rtx dst = ops[0], src = ops[1];
  if (REG_P (dst) && REG_P (src))
    return "";
  if (REG_P (dst) && (CONST_INT_P (src) || CONST_DOUBLE_P (src)))
    {
      HOST_WIDE_INT v = ez80_const_bits (src, GET_MODE (dst));
      rtx p[2];
      p[0] = GEN_INT (v & 0xffffff);
      p[1] = GEN_INT ((v >> 24) & 0xff);
      if ((v & 0xffffff) == 0)
	output_asm_insn ("or\ta, a\n\tsbc\thl, hl", p);
      else
	output_asm_insn ("ld\thl, %0", p);
      output_asm_insn ("ld\te, %1", p);
      return "";
    }
  if (REG_P (dst))
    return "ld\thl, %1\n\tld\te, %T1";
  return "ld\t%0, hl\n\tld\t%T0, e";
}

/* 48-bit moves.  The value lives in UDE:UHL or UIY:UBC.  */
const char *
ez80_output_movpdi (rtx *ops)
{
  rtx dst = ops[0], src = ops[1];
  bool dst_hl = REG_P (dst) && REGNO (dst) == EZ80_HL;
  bool src_hl = REG_P (src) && REGNO (src) == EZ80_HL;
  if (REG_P (dst) && REG_P (src))
    {
      if (REGNO (dst) == REGNO (src))
	return "";
      return src_hl ? "push\thl\n\tpop\tbc\n\tpush\tde\n\tpop\tiy"
		    : "push\tbc\n\tpop\thl\n\tpush\tiy\n\tpop\tde";
    }
  if (REG_P (dst) && CONST_INT_P (src))
    {
      HOST_WIDE_INT v = INTVAL (src);
      rtx p[2];
      p[0] = GEN_INT (v & 0xffffff);
      p[1] = GEN_INT ((v >> 24) & 0xffffff);
      output_asm_insn (dst_hl ? "ld\thl, %0\n\tld\tde, %1"
			      : "ld\tbc, %0\n\tld\tiy, %1", p);
      return "";
    }
  if (REG_P (dst))
    /* For UIY:UBC loads through IY, IY is written last.  */
    return dst_hl ? "ld\thl, %1\n\tld\tde, %T1"
		  : "ld\tbc, %1\n\tld\tiy, %T1";
  return src_hl ? "ld\t%0, hl\n\tld\t%T0, de"
		: "ld\t%0, bc\n\tld\t%T0, iy";
}

/* 64-bit moves (long long, long double), always in BC:UDE:UHL.  Only
   the low 16 bits of BC belong to the value, so stores write C and B
   separately.  */
const char *
ez80_output_movdi (rtx *ops)
{
  rtx dst = ops[0], src = ops[1];
  if (REG_P (dst) && REG_P (src))
    return "";
  if (REG_P (dst) && (CONST_INT_P (src) || CONST_DOUBLE_P (src)))
    {
      unsigned HOST_WIDE_INT v = ez80_const_bits (src, GET_MODE (dst));
      rtx p[3];
      p[0] = GEN_INT (v & 0xffffff);
      p[1] = GEN_INT ((v >> 24) & 0xffffff);
      p[2] = GEN_INT ((v >> 48) & 0xffff);
      if ((v & 0xffffff) == 0)
	output_asm_insn ("or\ta, a\n\tsbc\thl, hl", p);
      else
	output_asm_insn ("ld\thl, %0", p);
      output_asm_insn ("ld\tde, %1\n\tld\tbc, %2", p);
      return "";
    }
  if (REG_P (dst))
    return "ld\thl, %1\n\tld\tde, %T1\n\tld\tbc, %S1";
  return "ld\t%0, hl\n\tld\t%T0, de\n\tld\t%S0, c\n\tld\t%U0, b";
}

/* Pop N bytes of helper arguments into IY.  */
const char *
ez80_output_pop_iy (rtx *ops)
{
  HOST_WIDE_INT n = INTVAL (ops[0]);
  /* combine-stack-adjustments can merge this pop with a following
     argument-area allocation, leaving a net decrement.  */
  if (n < 0)
    {
      for (n = -n; n >= 3; n -= 3)
	output_asm_insn ("push\tiy", ops);
      for (; n > 0; n--)
	output_asm_insn ("dec\tsp", ops);
      return "";
    }
  for (; n >= 3; n -= 3)
    output_asm_insn ("pop\tiy", ops);
  for (; n > 0; n--)
    output_asm_insn ("inc\tsp", ops);
  return "";
}

/* Length of an SP adjustment by N using POP/PUSH of a register pair whose
   instructions are PAIR_LEN bytes each, plus INC/DEC SP for the rest.  */
int
ez80_sp_adjust_length (rtx n, int pair_len)
{
  HOST_WIDE_INT v = INTVAL (n);
  if (v < 0)
    v = -v;
  return (v / 3) * pair_len + v % 3;
}

const char *
ez80_output_sp_adjust (rtx *ops)
{
  HOST_WIDE_INT n = INTVAL (ops[0]);
  if (n > 0)
    {
      for (; n >= 3; n -= 3)
	output_asm_insn ("pop\t%1", ops);
      for (; n > 0; n--)
	output_asm_insn ("inc\tsp", ops);
    }
  else
    {
      n = -n;
      for (; n >= 3; n -= 3)
	output_asm_insn ("push\t%1", ops);
      for (; n > 0; n--)
	output_asm_insn ("dec\tsp", ops);
    }
  return "";
}

const char *
ez80_output_addpsi (rtx_insn *, rtx *ops)
{
  switch (which_alternative)
    {
    case 0:
      {
	HOST_WIDE_INT n = INTVAL (ops[2]);
	/* INC IY is 2 bytes; LEA IY,IY+d is 3.  */
	if (REGNO (ops[0]) == EZ80_IY && (n > 1 || n < -1))
	  return n < 0 ? "lea\t%0, %0 - %n2" : "lea\t%0, %0 + %2";
	const char *op = n > 0 ? "inc\t%0" : "dec\t%0";
	for (int i = 1; i < abs ((int) n); i++)
	  output_asm_insn (op, ops);
	return op;
      }
    case 1:
      {
	HOST_WIDE_INT d = INTVAL (ops[2]);
	return d < 0 ? "lea\t%0, %1 - %n2" : "lea\t%0, %1 + %2";
      }
    case 2:
      return "add\thl, %2";
    case 3:
    case 4:
      return "add\tiy, %2";
    case 5:
      return "ld\thl, %2\n\tadd\thl, %1";
    case 6:
      return "push\tde\n\tld\tde, %2\n\tadd\thl, de\n\tpop\tde";
    case 7:
      /* Any wide register = IX/IY + any constant (frame addresses beyond
	 the 8-bit displacement range), touching nothing else.  One
	 alternative for all four destinations: a separate IY one let LRA
	 narrow a reload to IY while IY was also needed for an address in
	 the same insn ("unable to find a register to spill").  */
      switch (REGNO (ops[0]))
	{
	case EZ80_IY:
	  if (REGNO (ops[1]) == EZ80_IY)
	    return "push\tde\n\tld\tde, %2\n\tadd\tiy, de\n\tpop\tde";
	  return "lea\tiy, %1 + 0\n\tpush\tde\n\tld\tde, %2\n\tadd\tiy, de\n\tpop\tde";
	case EZ80_HL:
	  return "lea\thl, %1 + 0\n\tpush\tde\n\tld\tde, %2\n\tadd\thl, de\n\tpop\tde";
	case EZ80_DE:
	  return "lea\tde, %1 + 0\n\tpush\thl\n\tld\thl, %2\n\tadd\thl, de\n\tex\tde, hl\n\tpop\thl";
	case EZ80_BC:
	  return "lea\tbc, %1 + 0\n\tpush\thl\n\tld\thl, %2\n\tadd\thl, bc\n\tpush\thl\n\tpop\tbc\n\tpop\thl";
	default:
	  gcc_unreachable ();
	}
    default:
      gcc_unreachable ();
    }
}

/* AND with a constant that has no bits above bit 15.  The result is
   built in A, a byte at a time, then zero-extended.  */
const char *
ez80_output_and_const (rtx *ops)
{
  HOST_WIDE_INT m = INTVAL (ops[2]) & 0xffffff;
  rtx p[4];
  p[0] = ops[0];
  p[1] = ops[1];
  p[2] = GEN_INT (m & 0xff);
  p[3] = GEN_INT ((m >> 8) & 0xff);
  unsigned d = REGNO (ops[0]);

  if (m <= 0xff)
    {
      /* Dest and source may be the same pair.  AND clears carry.  */
      output_asm_insn ("ld\ta, %L1", p);
      if (m != 0xff)
	output_asm_insn ("and\ta, %2", p);
      if (d == EZ80_HL)
	{
	  if (m == 0xff)
	    output_asm_insn ("or\ta, a", p);
	  output_asm_insn ("sbc\thl, hl", p);
	}
      else
	output_asm_insn ("ld\t%0, 0", p);
      return "ld\t%L0, a";
    }
  /* 16-bit mask; dest differs from source (earlyclobber).  */
  if (d == EZ80_HL)
    output_asm_insn ("or\ta, a\n\tsbc\thl, hl", p);
  else
    output_asm_insn ("ld\t%0, 0", p);
  output_asm_insn ("ld\ta, %L1", p);
  if ((m & 0xff) != 0xff)
    output_asm_insn ("and\ta, %2", p);
  output_asm_insn ("ld\t%L0, a", p);
  output_asm_insn ("ld\ta, %H1", p);
  if (((m >> 8) & 0xff) != 0xff)
    output_asm_insn ("and\ta, %3", p);
  return "ld\t%H0, a";
}

/* Load SImode value X into A:UBC (the second operand register of the
   CEdev long helpers).  */
void
ez80_load_abc (rtx x)
{
  rtx bc = gen_rtx_REG (PSImode, EZ80_BC);
  rtx a = gen_rtx_REG (QImode, EZ80_A);
  if (CONST_INT_P (x))
    {
      HOST_WIDE_INT v = INTVAL (x);
      emit_move_insn (bc, gen_int_mode (v & 0xffffff, PSImode));
      emit_move_insn (a, gen_int_mode ((v >> 24) & 0xff, QImode));
      return;
    }
  if (!MEM_P (x) && !REG_P (x))
    x = force_reg (SImode, x);
  emit_insn (gen_ez80_load_abcsi (x));
}

/* Store A:UBC into SImode or SFmode register DEST.  */
void
ez80_store_abc (rtx dest)
{
  emit_insn (gen_ez80_abc_to_hl ());
  emit_move_insn (dest, gen_rtx_REG (GET_MODE (dest), EZ80_HL));
}

/* Load an SFmode value into A:UBC.  */
void
ez80_load_abc_sf (rtx x)
{
  if (CONST_DOUBLE_P (x))
    {
      x = gen_int_mode (ez80_const_bits (x, SFmode), SImode);
      ez80_load_abc (x);
      return;
    }
  if (!MEM_P (x) && !REG_P (x))
    x = force_reg (SFmode, x);
  emit_insn (gen_ez80_load_abcsf (x));
}

/* Expand OP0 = OP1 <op> OP2 for a 64-bit helper that takes OP1 in
   BC:UDE:UHL and OP2 on the stack: push OP2, call, pop.  HELPER is the
   call insn (already generated, not yet emitted).  */
void
ez80_expand_stack_binop (rtx helper, machine_mode mode, rtx *ops)
{
  rtx hl = gen_rtx_REG (mode, EZ80_HL);
  emit_move_insn (hl, ops[2]);
  emit_insn (mode == DImode ? gen_pushdi1 (hl) : gen_pushdf1 (hl));
  emit_move_insn (hl, ops[1]);
  emit_insn (helper);
  emit_insn (gen_ez80_pop_iy (GEN_INT (9)));
  emit_move_insn (ops[0], hl);
}

/* Expand a 64-bit shift: the count is pushed as a 3-byte argument.  */
void
ez80_expand_ll_shift (rtx helper, rtx *ops)
{
  rtx hl = gen_rtx_REG (DImode, EZ80_HL);
  rtx cnt = gen_rtx_REG (QImode, EZ80_BC);
  emit_move_insn (cnt, ops[2]);
  emit_insn (gen_pushqi1 (cnt));
  emit_move_insn (hl, ops[1]);
  emit_insn (helper);
  emit_insn (gen_ez80_pop_iy (GEN_INT (3)));
  emit_move_insn (ops[0], hl);
}

/* Expand OP0 = HELPER (OP1) where both live in the fixed registers of
   modes MODE0 and MODE1 at HL (unary helpers and conversions).  */
void
ez80_expand_hl_unop (rtx helper, machine_mode mode0, machine_mode mode1,
		     rtx *ops)
{
  emit_move_insn (gen_rtx_REG (mode1, EZ80_HL), ops[1]);
  emit_insn (helper);
  emit_move_insn (ops[0], gen_rtx_REG (mode0, EZ80_HL));
}

/* Map a floating-point comparison the way ez80-clang does: NaNs are not
   considered, so each unordered variant behaves like its ordered
   counterpart.  ORDERED and UNORDERED are handled by the caller.  */
static enum rtx_code
ez80_float_code (enum rtx_code code)
{
  switch (code)
    {
    case UNLT: return LT;
    case UNLE: return LE;
    case UNGT: return GT;
    case UNGE: return GE;
    case UNEQ: return EQ;
    case LTGT: return NE;
    default: return code;
    }
}

/* Expand a compare-and-branch for MODE in DI, DF, PDI, SF.
   OPS are the cbranch operands.  */
void
ez80_expand_cbranch_wide (machine_mode mode, rtx *ops)
{
  enum rtx_code code = GET_CODE (ops[0]);
  rtx a = ops[1], b = ops[2];
  rtx label = gen_rtx_LABEL_REF (VOIDmode, ops[3]);
  bool fp = SCALAR_FLOAT_MODE_P (mode);

  if (fp)
    {
      if (code == ORDERED)
	{
	  emit_jump_insn (gen_jump (ops[3]));
	  emit_barrier ();
	  return;
	}
      if (code == UNORDERED)
	{
	  /* Never taken; the caller still wants an insn.  */
	  emit_insn (gen_rtx_USE (VOIDmode, const0_rtx));
	  return;
	}
      code = ez80_float_code (code);
    }

  if (code == GT || code == LE || code == GTU || code == LEU)
    {
      std::swap (a, b);
      code = swap_condition (code);
    }

  rtx cmp_b;
  if (!fp && (code == EQ || code == NE) && b == CONST0_RTX (mode)
      && (mode == DImode || mode == PDImode))
    cmp_b = const0_rtx;
  else if (mode == DImode || mode == DFmode)
    {
      rtx hl = gen_rtx_REG (mode, EZ80_HL);
      emit_move_insn (hl, b);
      emit_insn (mode == DImode ? gen_pushdi1 (hl) : gen_pushdf1 (hl));
      cmp_b = gen_rtx_MEM (mode, stack_pointer_rtx);
    }
  else if (mode == PDImode)
    {
      cmp_b = gen_rtx_REG (PDImode, EZ80_BC);
      emit_move_insn (cmp_b, b);
    }
  else
    {
      gcc_assert (mode == SFmode);
      ez80_load_abc_sf (b);
      cmp_b = gen_rtx_UNSPEC (SFmode,
			      gen_rtvec (2, gen_rtx_REG (PSImode, EZ80_BC),
					 gen_rtx_REG (QImode, EZ80_A)),
			      UNSPEC_ABC);
    }

  emit_move_insn (gen_rtx_REG (mode, EZ80_HL), a);
  rtx cmp = gen_rtx_fmt_ee (code, VOIDmode, gen_rtx_REG (mode, EZ80_HL),
			    cmp_b);
  rtx jump = gen_rtx_SET (pc_rtx,
			  gen_rtx_IF_THEN_ELSE (VOIDmode, cmp, label, pc_rtx));
  if (MEM_P (cmp_b))
    {
      /* The pushed operand is popped (into HL) between the compare and
	 the branch.  */
      rtx pop = gen_rtx_SET (stack_pointer_rtx,
			     plus_constant (Pmode, stack_pointer_rtx, 9));
      rtx clob = gen_rtx_CLOBBER (VOIDmode, gen_rtx_REG (PSImode, EZ80_HL));
      jump = gen_rtx_PARALLEL (VOIDmode, gen_rtvec (3, jump, pop, clob));
    }
  emit_jump_insn (jump);
}

/* Output the compare-and-branch built by ez80_expand_cbranch_wide.
   CMP is the comparison, B the second operand (a stack MEM, const0_rtx,
   or NULL when it is in fixed registers), LABEL the target.  */
/* Defined with the length measurement code below.  */
bool ez80_branch_short_p (rtx_insn *);

const char *
ez80_output_cbranch_wide (rtx_insn *insn, rtx cmp, rtx b, rtx label,
			  machine_mode mode)
{
  enum rtx_code code = GET_CODE (cmp);
  bool zero = b == const0_rtx;
  bool sgn = (code == LT || code == GE);
  bool fp = SCALAR_FLOAT_MODE_P (mode);
  const char *helper;

  if (mode == SFmode)
    helper = "__fcmp";
  else if (mode == DFmode)
    helper = "__dcmp";
  else if (mode == DImode)
    helper = zero ? "__llcmpzero" : sgn ? "__llcmps" : "__llcmpu";
  else
    helper = zero ? "__i48cmpzero" : sgn ? "__i48cmps" : "__i48cmpu";

  rtx p[2];
  p[0] = NULL_RTX;
  p[1] = label;
  char call[32];
  snprintf (call, sizeof call, "call\t%s", helper);
  output_asm_insn (call, p);
  if (b && MEM_P (b))
    output_asm_insn ("pop\thl\n\tpop\thl\n\tpop\thl", p);
  if (sgn && !fp)
    output_asm_insn ("call\tpe, __setflag", p);

  const char *cc;
  switch (code)
    {
    case EQ:  cc = "z"; break;
    case NE:  cc = "nz"; break;
    case LTU: cc = "c"; break;
    case GEU: cc = "nc"; break;
    case LT:  cc = "m"; break;
    case GE:  cc = "p"; break;
    default:  gcc_unreachable ();
    }
  char buf[32];
  bool jr = ez80_branch_short_p (insn) && !sgn;
  snprintf (buf, sizeof buf, "%s\t%s, %%l1", jr ? "jr" : "jp", cc);
  output_asm_insn (buf, p);
  return "";
}

const char *
ez80_output_cbranchsi (rtx_insn *insn, rtx *ops)
{
  enum rtx_code code = GET_CODE (ops[0]);
  bool short_ok = ez80_branch_short_p (insn);
  bool sgn = (code == LT || code == GE);
  output_asm_insn (sgn ? "call\t__lcmps" : "call\t__lcmpu", ops);
  const char *cc;
  switch (code)
    {
    case EQ:  cc = "z"; break;
    case NE:  cc = "nz"; break;
    case LTU: cc = "c"; break;
    case GEU: cc = "nc"; break;
    case LT:  output_asm_insn ("call\tpe, __setflag", ops); cc = "m"; break;
    case GE:  output_asm_insn ("call\tpe, __setflag", ops); cc = "p"; break;
    default:  gcc_unreachable ();
    }
  static char buf[32];
  bool jr = short_ok && !sgn;
  snprintf (buf, sizeof buf, "%s\t%s, %%l1", jr ? "jr" : "jp", cc);
  return buf;
}

int
ez80_branch_len (rtx_insn *insn, rtx)
{
  return get_attr_length (insn);
}

/* Output a conditional branch that has a short form only for
   Z/NZ/C/NC.  */
const char *
ez80_branch_template (const char *cc, bool short_ok)
{
  static char buf[32];
  bool jr = short_ok && (!strcmp (cc, "z") || !strcmp (cc, "nz")
			 || !strcmp (cc, "c") || !strcmp (cc, "nc"));
  snprintf (buf, sizeof buf, "%s\t%s, %%l3", jr ? "jr" : "jp", cc);
  return buf;
}

const char *
ez80_output_cbranch (rtx_insn *insn, rtx *ops, machine_mode mode)
{
  enum rtx_code code = GET_CODE (ops[0]);
  bool zero = CONST_INT_P (ops[2]) && INTVAL (ops[2]) == 0;
  bool short_ok = ez80_branch_short_p (insn);

  if (mode == PSImode)
    {
      bool hl_dead = GET_CODE (PATTERN (insn)) == PARALLEL;
      if (zero && (code == LT || code == GE))
	{
	  /* The sign is bit 23: ADD HL,HL moves it into carry, and JR C/NC
	     is shorter than JP M/P after a full test.  */
	  output_asm_insn (hl_dead ? "add\thl, hl"
			   : "push\thl\n\tadd\thl, hl\n\tpop\thl", ops);
	  return ez80_branch_template (code == LT ? "c" : "nc", short_ok);
	}
      if (zero)
	{
	  output_asm_insn ("add\thl, bc", ops);
	  output_asm_insn ("or\ta, a", ops);
	  output_asm_insn ("sbc\thl, bc", ops);
	}
      else
	{
	  output_asm_insn ("or\ta, a", ops);
	  output_asm_insn ("sbc\thl, %2", ops);
	  /* *cbranchpsi4_hl_dead: HL dies, so it needn't be restored.  */
	  if (!hl_dead)
	    output_asm_insn ("add\thl, %2", ops);
	}
      /* x > 0 and x <= 0: S and Z of the full test.  The JR comes last
	 so its displacement is the one the length attribute measured.  */
      if (code == GT)
	{
	  output_asm_insn ("jr\tz, $+6", ops);
	  return ez80_branch_template ("p", false);
	}
      if (code == LE)
	{
	  output_asm_insn (ez80_branch_template ("m", false), ops);
	  return ez80_branch_template ("z", short_ok);
	}
    }
  else
    {
      /* A byte's sign: BIT 7,A and a JR are 2 bytes shorter than
	 OR A,A and JP M/P.  */
      if (zero && (code == LT || code == GE) && short_ok)
	{
	  output_asm_insn ("bit\t7, a", ops);
	  return ez80_branch_template (code == LT ? "nz" : "z", true);
	}
      if (zero)
	output_asm_insn ("or\ta, a", ops);
      else
	output_asm_insn ("cp\ta, %2", ops);
    }

  switch (code)
    {
    case EQ:  return ez80_branch_template ("z", short_ok);
    case NE:  return ez80_branch_template ("nz", short_ok);
    case LTU: return ez80_branch_template ("c", short_ok);
    case GEU: return ez80_branch_template ("nc", short_ok);
    case LT:
      if (!zero)
	output_asm_insn ("call\tpe, __setflag", ops);
      return ez80_branch_template ("m", false);
    case GE:
      if (!zero)
	output_asm_insn ("call\tpe, __setflag", ops);
      return ez80_branch_template ("p", false);
    default:
      gcc_unreachable ();
    }
}

/* True if block MEM is (or may be) a local: its address uses the frame,
   or its MEM_EXPR is an automatic variable of this function.  */
bool
ez80_frame_mem_p (rtx mem)
{
  subrtx_iterator::array_type array;
  FOR_EACH_SUBRTX (iter, array, XEXP (mem, 0), ALL)
    if (REG_P (*iter)
	&& (VIRTUAL_REGISTER_P (*iter)
	    || REGNO (*iter) == EZ80_FP || REGNO (*iter) == EZ80_IX
	    || REGNO (*iter) == EZ80_AP || REGNO (*iter) == EZ80_SP))
      return true;
  tree expr = MEM_EXPR (mem);
  if (!expr)
    return false;
  tree base = get_base_address (expr);
  return base && DECL_P (base) && auto_var_in_fn_p (base, current_function_decl);
}

/* Counted loops (doloop_end) are faster but larger: innermost loops of
   functions optimized for speed only.  */
static bool
ez80_can_use_doloop_p (const widest_int &iterations,
		       const widest_int &iterations_max,
		       unsigned int loop_depth, bool entered_at_top)
{
  if (optimize_function_for_size_p (cfun))
    return false;
  return can_use_doloop_if_innermost (iterations, iterations_max,
				      loop_depth, entered_at_top);
}

/* True if A is known to hold the byte N just before INSN: walking back
   in the block, only stores of A are skipped until LD A,N (or XOR A,A for
   zero) is found.  */
bool
ez80_a_holds_const_p (rtx_insn *insn, HOST_WIDE_INT n)
{
  rtx a = gen_rtx_REG (QImode, EZ80_A);
  n = trunc_int_for_mode (n, QImode);
  for (rtx_insn *p = PREV_INSN (insn); p; p = PREV_INSN (p))
    {
      if (NOTE_P (p) || DEBUG_INSN_P (p))
	continue;
      if (!NONJUMP_INSN_P (p))
	return false;
      rtx set = single_set (p);
      if (!set || GET_CODE (PATTERN (p)) != SET)
	return false;
      rtx d = SET_DEST (set), src = SET_SRC (set);
      if (MEM_P (d) && rtx_equal_p (src, a)
	  && !reg_overlap_mentioned_p (a, XEXP (d, 0)))
	continue;
      if (REG_P (d) && REGNO (d) == EZ80_A)
	return CONST_INT_P (src)
	       && trunc_int_for_mode (INTVAL (src), QImode) == n;
      return false;
    }
  return false;
}

/* A mask the *cbranch_andpsi pattern can test: nonzero, and all in the
   low byte or all in the middle byte.  */
bool
ez80_low_byte_mask_p (HOST_WIDE_INT m)
{
  m &= 0xffffff;
  return m != 0 && ((m & ~(HOST_WIDE_INT) 0xff) == 0
		    || (m & ~(HOST_WIDE_INT) 0xff00) == 0);
}

/* Output a branch on bits of a value: OPS[0] is EQ/NE of
   (and X MASK) or (zero_extract X 1 POS) against zero, OPS[1] is X, OPS[2]
   MASK or POS, OPS[3] the label.  One bit is BIT n,x; several bits of one
   byte are AND A,m (the patterns clobber A or know it is dead).  */
const char *
ez80_output_bit_branch (rtx_insn *insn, rtx *ops)
{
  rtx test = XEXP (ops[0], 0);
  rtx x = ops[1];
  HOST_WIDE_INT m = GET_CODE (test) == ZERO_EXTRACT
		    ? HOST_WIDE_INT_1 << INTVAL (ops[2])
		    : INTVAL (ops[2]);
  bool wide = GET_MODE (x) != QImode;
  bool high = false;
  m &= wide ? 0xffff : 0xff;
  if (wide && (m & 0xff) == 0)
    {
      high = true;
      m >>= 8;
    }
  int bit = exact_log2 (m);
  char buf[48];
  const char *byte = !wide ? "%1" : high ? "%H1" : "%L1";
  if (bit >= 0)
    {
      snprintf (buf, sizeof buf, "bit\t%d, %s", bit, byte);
      output_asm_insn (buf, ops);
    }
  else
    {
      if (wide || !REG_P (x) || REGNO (x) != EZ80_A)
	{
	  snprintf (buf, sizeof buf, "ld\ta, %s", byte);
	  output_asm_insn (buf, ops);
	}
      snprintf (buf, sizeof buf, "and\ta, %d", (int) m);
      output_asm_insn (buf, ops);
    }
  return ez80_branch_template (GET_CODE (ops[0]) == EQ ? "z" : "nz",
			       ez80_branch_short_p (insn));
}

/* Output a 16-bit compare-and-branch through A (see *cbranchhi4).  */
const char *
ez80_output_cbranchhi (rtx_insn *insn, rtx *ops)
{
  enum rtx_code code = GET_CODE (ops[0]);
  bool zero = CONST_INT_P (ops[2]) && (INTVAL (ops[2]) & 0xffff) == 0;
  bool short_ok = ez80_branch_short_p (insn);

  if (code == EQ || code == NE)
    {
      if (zero)
	{
	  output_asm_insn ("ld\ta, %H1\n\tor\ta, %L1", ops);
	  return ez80_branch_template (code == EQ ? "z" : "nz", short_ok);
	}
      output_asm_insn ("ld\ta, %L1\n\tcp\ta, %L2", ops);
      char buf[32];
      if (code == NE)
	{
	  /* Low bytes differ: skip LD A,H1 (1) and CP A,H2 (1 or 2) to the
	     final JR/JP NZ, which is then taken.  The only branch to the
	     label must be the last instruction: branch shortening measures
	     a forward branch from the end of the insn, so an earlier JR to
	     the label could be up to 5 bytes out of range.  */
	  int skip = 2 + 1 + (REG_P (ops[2]) ? 1 : 2);
	  snprintf (buf, sizeof buf, "jr\tnz, $+%d", skip);
	  output_asm_insn (buf, ops);
	  output_asm_insn ("ld\ta, %H1\n\tcp\ta, %H2", ops);
	  return ez80_branch_template ("nz", short_ok);
	}
      /* Skip LD A,H1 (1), CP A,H2 (1 or 2) and the branch (2 or 4).  */
      int skip = 2 + 1 + (REG_P (ops[2]) ? 1 : 2) + (short_ok ? 2 : 4);
      snprintf (buf, sizeof buf, "jr\tnz, $+%d", skip);
      output_asm_insn (buf, ops);
      output_asm_insn ("ld\ta, %H1\n\tcp\ta, %H2", ops);
      return ez80_branch_template ("z", short_ok);
    }

  bool sgn = (code == LT || code == GE);
  if (zero && sgn)
    {
      output_asm_insn ("bit\t7, %H1", ops);
      return ez80_branch_template (code == LT ? "nz" : "z", short_ok);
    }
  output_asm_insn ("ld\ta, %L1\n\tsub\ta, %L2\n\tld\ta, %H1\n\tsbc\ta, %H2",
		   ops);
  switch (code)
    {
    case LTU: return ez80_branch_template ("c", short_ok);
    case GEU: return ez80_branch_template ("nc", short_ok);
    case LT:
      output_asm_insn ("call\tpe, __setflag", ops);
      return ez80_branch_template ("m", false);
    case GE:
      output_asm_insn ("call\tpe, __setflag", ops);
      return ez80_branch_template ("p", false);
    default:
      gcc_unreachable ();
    }
}

/* Output OPS[0] = OPS[1] CODE OPS[2] for HImode AND/IOR/XOR, a byte at a
   time through A.  OPS[0] and OPS[1] are the same register.  */
const char *
ez80_output_logichi (rtx *ops, enum rtx_code code)
{
  const char *op = code == AND ? "and" : code == IOR ? "or" : "xor";
  for (int hi = 0; hi < 2; hi++)
    {
      char buf[64];
      char b = hi ? 'H' : 'L';
      if (CONST_INT_P (ops[2]))
	{
	  int v = (INTVAL (ops[2]) >> (hi * 8)) & 0xff;
	  if ((code == AND && v == 0xff) || (code != AND && v == 0))
	    continue;
	  if ((code == AND && v == 0) || (code == IOR && v == 0xff))
	    {
	      snprintf (buf, sizeof buf, "ld\t%%%c0, %d", b, v);
	      output_asm_insn (buf, ops);
	      continue;
	    }
	}
      snprintf (buf, sizeof buf, "ld\ta, %%%c1\n\t%s\ta, %%%c2\n\tld\t%%%c0, a",
		b, op, b, b);
      output_asm_insn (buf, ops);
    }
  return "";
}

/* Whether a HImode left shift by COUNT is inlined: 1..3 or 8..10.  */
bool
ez80_hi_shl_inline_p (rtx count)
{
  if (!CONST_INT_P (count))
    return false;
  HOST_WIDE_INT n = INTVAL (count);
  return (n >= 1 && n <= 3) || (n >= 8 && n <= 10);
}

/* Whether a HImode right shift (CODE) by COUNT is inlined: by 1, or a
   logical shift by 8.  */
bool
ez80_hi_inline_shift_p (enum rtx_code code, rtx count)
{
  if (!CONST_INT_P (count))
    return false;
  HOST_WIDE_INT n = INTVAL (count);
  return n == 1 || (n == 8 && code == LSHIFTRT);
}

const char *
ez80_output_jump (rtx_insn *insn, rtx)
{
  return ez80_branch_short_p (insn) ? "jr\t%l0" : "jp\t%l0";
}

/* Canonicalize a comparison into one of EQ/NE/LTU/GEU/LT/GE with the
   first operand in a register, and emit the fused compare-and-branch.  */
void
ez80_expand_cbranch (machine_mode mode, rtx *ops)
{
  enum rtx_code code = GET_CODE (ops[0]);
  rtx a = ops[1], b = ops[2];

  if (CONSTANT_P (a) && !CONSTANT_P (b))
    {
      std::swap (a, b);
      code = swap_condition (code);
    }

  if (mode == PSImode && (code == GT || code == LE) && b == const0_rtx)
    ;
  else if (code == GT || code == LE || code == GTU || code == LEU)
    {
      bool done = false;
      if (CONST_INT_P (b))
	{
	  /* x > c  <=>  x >= c+1, as long as c+1 does not wrap.  */
	  HOST_WIDE_INT c = INTVAL (b);
	  int bits = GET_MODE_BITSIZE (mode);
	  bool uns = (code == GTU || code == LEU);
	  HOST_WIDE_INT max = uns ? (HOST_WIDE_INT_1 << bits) - 1
				  : (HOST_WIDE_INT_1 << (bits - 1)) - 1;
	  HOST_WIDE_INT cv = uns ? (c & max) : c;
	  if (cv < max)
	    {
	      b = gen_int_mode (cv + 1, mode);
	      code = (code == GT ? GE : code == LE ? LT
		      : code == GTU ? GEU : LTU);
	      done = true;
	    }
	}
      if (!done)
	{
	  std::swap (a, b);
	  code = swap_condition (code);
	}
    }

  a = force_reg (mode, a);
  if (mode == HImode)
    {
      if (!CONST_INT_P (b))
	b = force_reg (mode, b);
    }
  else if (mode == PSImode)
    {
      if (!(CONST_INT_P (b) && INTVAL (b) == 0))
	b = force_reg (mode, b);
    }
  else if (!(REG_P (b) || CONST_INT_P (b)
	     || (MEM_P (b) && ez80_simple_mem_p (b))))
    b = force_reg (mode, b);

  rtx cmp = gen_rtx_fmt_ee (code, VOIDmode, a, b);
  rtx label = gen_rtx_LABEL_REF (VOIDmode, ops[3]);
  rtx jump = gen_rtx_SET (pc_rtx,
			  gen_rtx_IF_THEN_ELSE (VOIDmode, cmp, label, pc_rtx));
  if (mode == HImode)
    jump = gen_rtx_PARALLEL (VOIDmode, gen_rtvec (2, jump,
	     gen_rtx_CLOBBER (VOIDmode, gen_rtx_REG (QImode, EZ80_A))));
  emit_jump_insn (jump);
}

/* OPS[0] = (OPS[2] <OPS[1]> OPS[3]) as 0/1, by branching.  */
void
ez80_expand_cstore (machine_mode mode, rtx *ops)
{
  enum rtx_code code = GET_CODE (ops[1]);
  rtx a = ops[2], b = ops[3];
  if (code == GTU || code == LEU)
    {
      std::swap (a, b);
      code = swap_condition (code);
    }
  if ((code == LTU || code == GEU) && GET_MODE (ops[0]) == PSImode
      && !CONSTANT_P (a))
    {
      a = force_reg (mode, a);
      if (mode == PSImode || !CONST_INT_P (b))
	b = force_reg (mode, b);
      rtx t = gen_reg_rtx (PSImode);
      if (mode == PSImode)
	emit_insn (code == LTU ? gen_ez80_sltupsi (t, a, b)
			       : gen_ez80_sgeupsi (t, a, b));
      else
	emit_insn (code == LTU ? gen_ez80_sltuhi (t, a, b)
			       : gen_ez80_sgeuhi (t, a, b));
      emit_move_insn (ops[0], t);
      return;
    }

  rtx t = gen_reg_rtx (GET_MODE (ops[0]));
  rtx_code_label *done = gen_label_rtx ();
  rtx bops[4] = { ops[1], ops[2], ops[3], done };
  emit_move_insn (t, const1_rtx);
  ez80_expand_cbranch (mode, bops);
  rtx_insn *jump = get_last_insn ();
  JUMP_LABEL (jump) = done;
  LABEL_NUSES (done)++;
  emit_move_insn (t, const0_rtx);
  emit_label (done);
  emit_move_insn (ops[0], t);
}

/* Far frame accesses.  An operand (ix+d) with d outside -128..127 is
   handled by moving IX by K before the insn and back after it, so the
   insn itself sees (ix+d-K).  DE is preserved; flags are not live across
   insns in this port.  */
static HOST_WIDE_INT ez80_ix_shift;

static bool
ez80_far_ix_mem_p (rtx op, HOST_WIDE_INT *d)
{
  if (!MEM_P (op))
    return false;
  rtx x = XEXP (op, 0);
  if (GET_CODE (x) != PLUS || !REG_P (XEXP (x, 0))
      || REGNO (XEXP (x, 0)) != EZ80_IX || !CONST_INT_P (XEXP (x, 1)))
    return false;
  *d = INTVAL (XEXP (x, 1));
  return !(*d >= -128
	   && *d + ez80_last_byte_offset (GET_MODE (op)) <= 127);
}

static void
ez80_output_ix_add (FILE *f, HOST_WIDE_INT k)
{
  /* Same choice for K and -K, so ez80_far_ix_length can predict it.  */
  if (k >= -127 && k <= 127)
    fprintf (f, "\tlea\tix, ix %c %d\n", k < 0 ? '-' : '+',
	     (int) (k < 0 ? -k : k));
  else
    fprintf (f, "\tpush\tde\n\tld\tde, %d\n\tadd\tix, de\n\tpop\tde\n",
	     (int) k);
}

/* Extra bytes ez80_final_prescan_insn and the postscan hook emit around
   INSN (ADJUST_INSN_LENGTH), so branch shortening sees them.  */
int
ez80_far_ix_length (rtx_insn *insn)
{
  if (!INSN_P (insn))
    return 0;
  subrtx_iterator::array_type array;
  FOR_EACH_SUBRTX (iter, array, PATTERN (insn), ALL)
    {
      HOST_WIDE_INT d;
      if (ez80_far_ix_mem_p (const_cast<rtx> (*iter), &d))
	{
	  HOST_WIDE_INT k = d + 128;
	  /* lea ix,ix+k (3 bytes) or push de/ld de,k/add ix,de/pop de (8),
	     before and after.  */
	  return (k >= -127 && k <= 127) ? 6 : 16;
	}
    }
  return 0;
}

/* ---------------------------------------------------------------------- */
/* Exact instruction lengths.

   Length attributes written by hand were 30% too long on average, which
   made branch shortening turn hundreds of JRs into JPs.  Instead, the
   length of an insn is measured: its output template is printed to a
   scratch file and each instruction is sized by ez80_asm_line_length.
   Branch patterns' "length" attribute only says whether the target is in
   JR range (2) or not (4).  Branch shortening measures a forward
   branch from the end of the insn and a backward one from its start, so
   the window is -116..127: the JR is the insn's last instruction, or
   inside it after at most 10 bytes of compare code; ADJUST_INSN_LENGTH turns that into the exact
   length of the form chosen, and the output routines ask
   ez80_branch_short_p which form branch shortening settled on.  */

/* Classify one operand (spaces removed, lower case).  */
enum ez80_opk { OK_R8, OK_X8, OK_RP, OK_XR, OK_IHL, OK_IRR, OK_ISP, OK_IXR,
		OK_IXD, OK_INN, OK_XD, OK_SYS, OK_IMM };

static enum ez80_opk
ez80_operand_kind (const char *o)
{
  static const char *const r8[] = { "a", "b", "c", "d", "e", "h", "l" };
  for (const char *r : r8)
    if (!strcmp (o, r))
      return OK_R8;
  if (!strcmp (o, "ixh") || !strcmp (o, "ixl") || !strcmp (o, "iyh")
      || !strcmp (o, "iyl"))
    return OK_X8;
  if (!strcmp (o, "bc") || !strcmp (o, "de") || !strcmp (o, "hl")
      || !strcmp (o, "sp"))
    return OK_RP;
  if (!strcmp (o, "ix") || !strcmp (o, "iy"))
    return OK_XR;
  if (!strcmp (o, "(hl)"))
    return OK_IHL;
  if (!strcmp (o, "(bc)") || !strcmp (o, "(de)"))
    return OK_IRR;
  if (!strcmp (o, "(sp)"))
    return OK_ISP;
  if (!strcmp (o, "(ix)") || !strcmp (o, "(iy)"))
    return OK_IXR;
  size_t n = strlen (o);
  if (o[0] == '(' && n > 1 && o[n - 1] == ')')
    {
      if ((!strncmp (o, "(ix", 3) || !strncmp (o, "(iy", 3))
	  && (o[3] == '+' || o[3] == '-'))
	return OK_IXD;
      return OK_INN;
    }
  if ((!strncmp (o, "ix", 2) || !strncmp (o, "iy", 2))
      && (o[2] == '+' || o[2] == '-'))
    return OK_XD;
  if (!strcmp (o, "i") || !strcmp (o, "r") || !strcmp (o, "mb"))
    return OK_SYS;
  return OK_IMM;
}

static bool
ez80_word_in (const char *w, const char *const *list, size_t n)
{
  for (size_t i = 0; i < n; i++)
    if (!strcmp (w, list[i]))
      return true;
  return false;
}
#define EZ80_IN(W, L) ez80_word_in ((W), (L), ARRAY_SIZE (L))

/* Bytes of one assembly line in ADL mode: 0 for blank lines, labels and
   comments, -1 if it is not an instruction this function knows.  */
static int
ez80_asm_line_length (const char *line)
{
  char buf[128];
  size_t n = 0;
  for (const char *p = line; *p && *p != ';' && n + 1 < sizeof buf; p++)
    if (!ISSPACE (*p) || (n && buf[n - 1] != ' '))
      buf[n++] = ISSPACE (*p) ? ' ' : TOLOWER (*p);
  while (n && buf[n - 1] == ' ')
    n--;
  buf[n] = 0;
  if (!n || buf[n - 1] == ':')
    return 0;

  /* Mnemonic, optional .suffix, operands.  */
  char mn[16], suf[8] = "";
  size_t i = 0, j = 0;
  while (buf[i] && buf[i] != ' ' && buf[i] != '.' && j + 1 < sizeof mn)
    mn[j++] = buf[i++];
  mn[j] = 0;
  if (buf[i] == '.')
    {
      i++;
      j = 0;
      while (buf[i] && buf[i] != ' ' && j + 1 < sizeof suf)
	suf[j++] = buf[i++];
      suf[j] = 0;
    }
  char ops[2][64] = { "", "" };
  int nops = 0;
  if (buf[i] == ' ')
    {
      i++;
      j = 0;
      nops = 1;
      for (; buf[i]; i++)
	{
	  if (buf[i] == ',')
	    {
	      if (nops == 2)
		return -1;
	      ops[0][j] = 0;
	      nops = 2;
	      j = 0;
	      continue;
	    }
	  if (buf[i] != ' ' && j + 1 < sizeof ops[0])
	    ops[nops - 1][j++] = buf[i];
	}
      ops[nops - 1][j] = 0;
    }
  int pre = suf[0] ? 1 : 0;
  int imm = (!strcmp (suf, "sis") || !strcmp (suf, "lis") || !strcmp (suf, "s"))
	    ? 2 : 3;
  enum ez80_opk k0 = nops >= 1 ? ez80_operand_kind (ops[0]) : OK_IMM;
  enum ez80_opk k1 = nops >= 2 ? ez80_operand_kind (ops[1]) : OK_IMM;
  enum ez80_opk last = nops == 2 ? k1 : k0;

  static const char *const one[] = { "nop", "rla", "rra", "rlca", "rrca",
    "cpl", "ccf", "scf", "daa", "exx", "di", "ei", "halt" };
  static const char *const ed2[] = { "neg", "rld", "rrd", "ldi", "ldir",
    "ldd", "lddr", "cpi", "cpir", "cpd", "cpdr", "reti", "retn", "slp",
    "stmix", "rsmix", "ini", "inir", "ind", "indr", "outi", "otir", "outd",
    "otdr", "mlt" };
  static const char *const cb[] = { "rlc", "rrc", "rl", "rr", "sla", "sra",
    "srl", "bit", "set", "res" };
  static const char *const alu[] = { "add", "adc", "sub", "sbc", "and",
    "xor", "or", "cp", "tst" };

  if (nops == 0 && EZ80_IN (mn, one))
    return pre + 1;
  if (EZ80_IN (mn, ed2))
    return pre + 2;
  if (!strcmp (mn, "ret") || !strcmp (mn, "rst"))
    return pre + 1;
  if (!strcmp (mn, "jr") || !strcmp (mn, "djnz"))
    return pre + 2;
  if (!strcmp (mn, "im"))
    return 2;
  if (!strcmp (mn, "jp") || !strcmp (mn, "call"))
    {
      if (last == OK_IHL)
	return pre + 1;
      if (last == OK_IXR)
	return pre + 2;
      return pre + 1 + imm;
    }
  if (!strcmp (mn, "push") || !strcmp (mn, "pop"))
    return pre + (k0 == OK_XR ? 2 : 1);
  if (!strcmp (mn, "ex"))
    {
      if (!strcmp (ops[0], "de") || !strncmp (ops[0], "af", 2))
	return 1;
      if (k0 == OK_ISP)
	return pre + (k1 == OK_XR ? 2 : 1);
      return -1;
    }
  if (!strcmp (mn, "inc") || !strcmp (mn, "dec"))
    switch (k0)
      {
      case OK_R8: case OK_RP: case OK_IHL: return pre + 1;
      case OK_X8: case OK_XR: return pre + 2;
      case OK_IXD: return pre + 3;
      default: return -1;
      }
  if (!strcmp (mn, "lea") || !strcmp (mn, "pea"))
    return pre + 3;
  if (EZ80_IN (mn, cb))
    switch (last)
      {
      case OK_R8: case OK_IHL: return pre + 2;
      case OK_IXD: return pre + 4;
      default: return -1;
      }
  if (EZ80_IN (mn, alu))
    {
      if (nops == 2 && !strcmp (ops[0], "hl") && k1 == OK_RP
	  && (!strcmp (mn, "add") || !strcmp (mn, "adc")
	      || !strcmp (mn, "sbc")))
	return pre + (!strcmp (mn, "add") ? 1 : 2);
      if (nops == 2 && !strcmp (mn, "add") && k0 == OK_XR)
	return pre + 2;
      int base = !strcmp (mn, "tst") ? 1 : 0;
      switch (last)
	{
	case OK_R8: case OK_IHL: return pre + base + 1;
	case OK_X8: case OK_IMM: return pre + base + 2;
	case OK_IXD: return pre + base + 3;
	default: return -1;
	}
    }
  if (!strcmp (mn, "ld") && nops == 2)
    {
      bool d8 = k0 == OK_R8 || k0 == OK_X8, s8 = k1 == OK_R8 || k1 == OK_X8;
      bool dw = k0 == OK_RP || k0 == OK_XR, sw = k1 == OK_RP || k1 == OK_XR;
      if (d8 && s8)
	return pre + ((k0 == OK_X8 || k1 == OK_X8) ? 2 : 1);
      if (d8 && k1 == OK_IMM)
	return pre + (k0 == OK_X8 ? 3 : 2);
      if ((k0 == OK_R8 && k1 == OK_IHL) || (k0 == OK_IHL && k1 == OK_R8))
	return pre + 1;
      if (k0 == OK_IHL && k1 == OK_IMM)
	return pre + 2;
      if ((k0 == OK_R8 && k1 == OK_IRR) || (k0 == OK_IRR && k1 == OK_R8))
	return pre + 1;
      if ((k0 == OK_R8 && k1 == OK_IXD) || (k0 == OK_IXD && k1 == OK_R8))
	return pre + 3;
      if (k0 == OK_IXD && k1 == OK_IMM)
	return pre + 4;
      if ((k0 == OK_R8 && k1 == OK_INN) || (k0 == OK_INN && k1 == OK_R8))
	return pre + 1 + imm;
      if (k0 == OK_SYS || k1 == OK_SYS)
	return 2;
      if (dw && k1 == OK_IMM)
	return pre + (k0 == OK_XR ? 2 : 1) + imm;
      if (dw && k1 == OK_INN)
	return pre + (!strcmp (ops[0], "hl") ? 1 : 2) + imm;
      if (k0 == OK_INN && sw)
	return pre + (!strcmp (ops[1], "hl") ? 1 : 2) + imm;
      if (!strcmp (ops[0], "sp") && sw)
	return pre + (k1 == OK_XR ? 2 : 1);
      if ((dw && k1 == OK_IXD) || (k0 == OK_IXD && sw))
	return pre + 3;
      if ((dw && k1 == OK_IHL) || (k0 == OK_IHL && sw))
	return pre + 2;
      return -1;
    }
  if (!strcmp (mn, "in0") || !strcmp (mn, "out0"))
    return 3;
  if (!strcmp (mn, "in") || !strcmp (mn, "out"))
    return 2;
  return -1;
}

/* Total bytes of the instructions in TEXT, or -1.  */
static int
ez80_asm_text_length (const char *text, size_t len)
{
  int total = 0;
  size_t start = 0;
  for (size_t i = 0; i <= len; i++)
    if (i == len || text[i] == '\n')
      {
	char line[160];
	size_t n = MIN (i - start, sizeof line - 1);
	memcpy (line, text + start, n);
	line[n] = 0;
	int l = ez80_asm_line_length (line);
	if (l < 0)
	  return -1;
	total += l;
	start = i + 1;
      }
  return total;
}

/* -1: decide from the insn's length; 0/1: force the long/short branch form
   (while measuring).  */
static int ez80_force_short = -1;
static FILE *ez80_measure_file;

/* Bytes INSN's output template produces, with a branch in its short form
   if SHORT_P, or -1 if they can't be counted.  Does not include the far
   frame access code added around the insn.  */
static int
ez80_measure_insn (rtx_insn *insn, bool short_p)
{
  int code = recog_memoized (insn);
  if (code < 0 || asm_noperands (PATTERN (insn)) >= 0)
    return -1;
  if (!ez80_measure_file && !(ez80_measure_file = tmpfile ()))
    return -1;

  recog_data_d saved_recog = recog_data;
  int saved_alt = which_alternative;
  FILE *saved_out = asm_out_file;
  int saved_force = ez80_force_short;
  int saved_print = flag_print_asm_name;
  int saved_verbose = flag_verbose_asm;

  int result = -1;
  extract_insn (insn);
  if (constrain_operands (reload_completed, get_enabled_alternatives (insn)))
    {
      asm_out_file = ez80_measure_file;
      ez80_force_short = short_p;
      flag_print_asm_name = 0;
      flag_verbose_asm = 0;
      rewind (asm_out_file);
      const char *templ = get_insn_template (code, insn);
      if (templ && templ[0])
	output_asm_insn (templ, recog_data.operand);
      fflush (asm_out_file);
      long size = ftell (asm_out_file);
      if (size >= 0 && size < 4096)
	{
	  char text[4096];
	  rewind (asm_out_file);
	  if (fread (text, 1, size, asm_out_file) == (size_t) size)
	    result = ez80_asm_text_length (text, size);
	}
    }

  asm_out_file = saved_out;
  ez80_force_short = saved_force;
  flag_print_asm_name = saved_print;
  flag_verbose_asm = saved_verbose;
  recog_data = saved_recog;
  which_alternative = saved_alt;
  return result;
}

static bool
ez80_branch_length_attr_p (rtx_insn *insn)
{
  return JUMP_P (insn) && insn_variable_length_p (insn);
}

/* ADJUST_INSN_LENGTH.  LENGTH is the attribute value: for a branch, 2 if
   its target is in JR range and 4 if not.  */
int
ez80_adjust_insn_length (rtx_insn *insn, int length)
{
  int extra = ez80_far_ix_length (insn);
  if (!INSN_P (insn) || ez80_force_short >= 0)
    return length + extra;
  bool branch = ez80_branch_length_attr_p (insn);
  int m = ez80_measure_insn (insn, branch && length == 2);
  if (m < 0)
    /* Unknown output: keep the attribute (always the long form for a
       branch, so ez80_branch_short_p agrees).  */
    return (branch ? 32 : length) + extra;
  return m + extra;
}

/* Whether branch INSN uses its short (JR) form.  */
bool
ez80_branch_short_p (rtx_insn *insn)
{
  if (ez80_force_short >= 0)
    return ez80_force_short;
  int short_len = ez80_measure_insn (insn, true);
  if (short_len < 0)
    return false;
  return get_attr_length (insn) == short_len + ez80_far_ix_length (insn);
}

void
ez80_final_prescan_insn (rtx_insn *insn, rtx *ops, int nops)
{
  ez80_ix_shift = 0;
  HOST_WIDE_INT k = 0;
  bool found = false;
  for (int i = 0; i < nops; i++)
    {
      HOST_WIDE_INT d;
      if (!ez80_far_ix_mem_p (ops[i], &d))
	continue;
      if (!found)
	{
	  /* Land the access at the low end of the window, so the bytes
	     of a wide value and any second far operand fit too.  */
	  k = d + 128;
	  found = true;
	}
      HOST_WIDE_INT nd = d - k;
      gcc_assert (nd >= -128
		  && nd + ez80_last_byte_offset (GET_MODE (ops[i])) <= 127);
      ops[i] = replace_equiv_address_nv (ops[i],
					 plus_constant (Pmode,
							gen_rtx_REG (Pmode,
								     EZ80_IX),
							nd));
    }
  if (!found)
    return;
  gcc_assert (!JUMP_P (insn) && !CALL_P (insn));
  ez80_output_ix_add (asm_out_file, k);
  ez80_ix_shift = k;
}

static void
ez80_asm_final_postscan_insn (FILE *f, rtx_insn *, rtx *, int)
{
  if (ez80_ix_shift)
    {
      ez80_output_ix_add (f, -ez80_ix_shift);
      ez80_ix_shift = 0;
    }
}

/* Like ez80-clang (which uses the WebAssembly convention), name a main that
   takes parameters __main_argc_argv.  CEdev's cedev-obj looks for that
   symbol to set HAS_MAIN_ARGC_ARGV, and only then does crt0 build argc and
   argv from Ans before calling it; a plain _main is called with neither.  */
static tree
ez80_mangle_decl_assembler_name (tree decl, tree id)
{
  if (TREE_CODE (decl) == FUNCTION_DECL
      && DECL_NAME (decl) && MAIN_NAME_P (DECL_NAME (decl))
      && TREE_PUBLIC (decl) && DECL_FILE_SCOPE_P (decl))
    {
      tree args = TYPE_ARG_TYPES (TREE_TYPE (decl));
      if (args && TREE_VALUE (args) != void_type_node)
	return get_identifier ("__main_argc_argv");
    }
  return id;
}

/* CEdev keeps the floating-point environment in an ordinary global,
   __fe_cur_env, which <fenv.h> reads and writes inline and the libm
   routines update.  GCC assumes math builtins write nothing but errno, so
   treat __fe_cur_env as possibly being errno: then any errno-writing math
   call is also assumed to clobber it.  */
static bool
ez80_ref_may_alias_errno (ao_ref *ref)
{
  tree base = ao_ref_base (ref);
  if (DECL_P (base) && DECL_NAME (base)
      && strcmp (IDENTIFIER_POINTER (DECL_NAME (base)), "__fe_cur_env") == 0)
    return true;
  return default_ref_may_alias_errno (ref);
}

/* Aggregates wider than one 3-byte word get BLKmode, so they stay in
   memory.  In a multi-word pseudo GCC would insert/extract fields word by
   word, and with 3-byte words the last "word" of a 4- or 8-byte value runs
   past its end (a union { uint64_t; uint16_t[4]; } stored its third word
   over the caller's saved IX).  */
static bool
ez80_member_type_forces_blk (const_tree field, machine_mode)
{
  const_tree t = TREE_CODE (field) == FIELD_DECL ? DECL_CONTEXT (field)
						 : field;
  tree size = TYPE_SIZE_UNIT (t);
  return size && (!tree_fits_uhwi_p (size)
		  || tree_to_uhwi (size) > UNITS_PER_WORD);
}

/* __attribute__((tiflags)): a TI-OS routine that expects IY to point at
   the OS flags (0xD00080).  ez80-clang loads IY before such calls.  */
TARGET_GNU_ATTRIBUTES (ez80_attribute_table,
{
  /* name, min, max, decl_req, type_req, fn_type_req, affects_type_identity,
     handler, exclude */
  { "tiflags", 0, 0, false, true, true, false, NULL, NULL },
});

#define EZ80_TI_FLAGS 0xD00080

static bool
ez80_tiflags_type_p (const_tree fntype)
{
  return fntype && lookup_attribute ("tiflags", TYPE_ATTRIBUTES (fntype));
}

/* TI-OS routines preserve IY (it must keep pointing at the flags), so
   calls to tiflags functions use an ABI where IY survives the call and
   one IY load serves several OS calls, as with ez80-clang.  */
#define EZ80_ABI_TIFLAGS 1

static const predefined_function_abi &
ez80_tiflags_abi (void)
{
  predefined_function_abi &abi = function_abis[EZ80_ABI_TIFLAGS];
  if (!abi.initialized_p ())
    {
      HARD_REG_SET clobbers = default_function_abi.full_reg_clobbers ();
      CLEAR_HARD_REG_BIT (clobbers, EZ80_IY);
      abi.initialize (EZ80_ABI_TIFLAGS, clobbers);
    }
  return abi;
}

static const predefined_function_abi &
ez80_fntype_abi (const_tree fntype)
{
  return ez80_tiflags_type_p (fntype) ? ez80_tiflags_abi ()
				      : default_function_abi;
}

static const predefined_function_abi &
ez80_insn_callee_abi (const rtx_insn *insn)
{
  rtx call = get_call_rtx_from (insn);
  if (call && MEM_P (XEXP (call, 0)))
    {
      rtx addr = XEXP (XEXP (call, 0), 0);
      if (GET_CODE (addr) == SYMBOL_REF && SYMBOL_REF_DECL (addr)
	  && TREE_CODE (SYMBOL_REF_DECL (addr)) == FUNCTION_DECL
	  && ez80_tiflags_type_p (TREE_TYPE (SYMBOL_REF_DECL (addr))))
	return ez80_tiflags_abi ();
    }
  return default_function_abi;
}

/* Expand a call (RETVAL null for a void call) to MEM with NARGS.  */
void
ez80_expand_call (rtx retval, rtx mem, rtx nargs)
{
  rtx addr = XEXP (mem, 0);
  bool tiflags = false;
  if (GET_CODE (addr) == SYMBOL_REF)
    {
      tree decl = SYMBOL_REF_DECL (addr);
      tiflags = decl && TREE_CODE (decl) == FUNCTION_DECL
		&& ez80_tiflags_type_p (TREE_TYPE (decl));
    }
  else
    mem = gen_rtx_MEM (QImode, force_reg (PSImode, addr));

  rtx iy = gen_rtx_REG (PSImode, EZ80_IY);
  if (tiflags)
    emit_move_insn (iy, gen_int_mode (EZ80_TI_FLAGS, PSImode));
  rtx call = gen_rtx_CALL (VOIDmode, mem, nargs);
  if (retval)
    call = gen_rtx_SET (retval, call);
  rtx_insn *insn = emit_call_insn (call);
  if (tiflags)
    use_reg (&CALL_INSN_FUNCTION_USAGE (insn), iy);
}

/* C23 _BitInt: little-endian 32-bit limbs, bits above N unspecified.
   Multiplication and division of large _BitInts call __mulbitint3 /
   __divmodbitint4 (runtime/).  */
static bool
ez80_c_bitint_type_info (int, struct bitint_info *info)
{
  /* The lowering needs limbs at least half as wide as the widest normal
     integer (64-bit long long), so 32-bit limbs; ez80-clang has no
     _BitInt on this target, so there is no layout to match.  */
  info->limb_mode = SImode;
  info->abi_limb_mode = SImode;
  info->big_endian = false;
  info->extended = bitint_ext_undef;
  return true;
}

/* Target builtins: ez80-clang's __builtin_bitreverse{8,16,24,32,64}.  */
enum ez80_builtin
{
  EZ80_BUILTIN_BITREV8,
  EZ80_BUILTIN_BITREV16,
  EZ80_BUILTIN_BITREV24,
  EZ80_BUILTIN_BITREV32,
  EZ80_BUILTIN_BITREV48,
  EZ80_BUILTIN_BITREV64,
  EZ80_BUILTIN_MAX
};

static tree ez80_builtin_decls[EZ80_BUILTIN_MAX];

static void
ez80_init_builtins (void)
{
  static const char *const names[EZ80_BUILTIN_MAX] = {
    "__builtin_bitreverse8", "__builtin_bitreverse16",
    "__builtin_bitreverse24", "__builtin_bitreverse32",
    "__builtin_bitreverse48", "__builtin_bitreverse64"
  };
  tree types[EZ80_BUILTIN_MAX] = {
    unsigned_char_type_node, short_unsigned_type_node, unsigned_type_node,
    long_unsigned_type_node, build_nonstandard_integer_type (48, 1),
    long_long_unsigned_type_node
  };
  for (int i = 0; i < EZ80_BUILTIN_MAX; i++)
    {
      /* ez80-clang has no __builtin_bitreverse48 (CEdev's header falls back
	 to libcrt), and programs may define one, as the toolchain's
	 math_test example does.  Keep the name free.  */
      if (i == EZ80_BUILTIN_BITREV48)
	continue;
      tree fntype = build_function_type_list (types[i], types[i], NULL_TREE);
      tree decl = add_builtin_function (names[i], fntype, i, BUILT_IN_MD,
					NULL, NULL_TREE);
      TREE_READONLY (decl) = 1;
      TREE_NOTHROW (decl) = 1;
      ez80_builtin_decls[i] = decl;
    }
}

static tree
ez80_builtin_decl (unsigned code, bool)
{
  if (code >= EZ80_BUILTIN_MAX || !ez80_builtin_decls[code])
    return error_mark_node;
  return ez80_builtin_decls[code];
}

static rtx
ez80_expand_builtin (tree exp, rtx target, rtx, machine_mode, int)
{
  tree fndecl = TREE_OPERAND (CALL_EXPR_FN (exp), 0);
  unsigned code = DECL_MD_FUNCTION_CODE (fndecl);
  machine_mode mode = TYPE_MODE (TREE_TYPE (TREE_TYPE (fndecl)));
  rtx arg = expand_normal (CALL_EXPR_ARG (exp, 0));
  if (GET_MODE (arg) != mode && GET_MODE (arg) != VOIDmode)
    arg = convert_to_mode (mode, arg, 1);
  if (!target || GET_MODE (target) != mode || !REG_P (target))
    target = gen_reg_rtx (mode);

  int regno = code == EZ80_BUILTIN_BITREV8 ? EZ80_A : EZ80_HL;
  rtx reg = gen_rtx_REG (mode, regno);
  emit_move_insn (reg, arg);
  switch (code)
    {
    case EZ80_BUILTIN_BITREV8: emit_insn (gen_ez80_bitrevqi ()); break;
    case EZ80_BUILTIN_BITREV16: emit_insn (gen_ez80_bitrevhi ()); break;
    case EZ80_BUILTIN_BITREV24: emit_insn (gen_ez80_bitrevpsi ()); break;
    case EZ80_BUILTIN_BITREV32: emit_insn (gen_ez80_bitrevsi ()); break;
    case EZ80_BUILTIN_BITREV48: emit_insn (gen_ez80_bitrevpdi ()); break;
    case EZ80_BUILTIN_BITREV64: emit_insn (gen_ez80_bitrevdi ()); break;
    default: gcc_unreachable ();
    }
  emit_move_insn (target, reg);
  return target;
}

/* Emit a 3-byte .init_array/.fini_array entry, named like ez80-clang does
   (".init_array.N"), with no alignment padding between entries.  */
static void
ez80_ctor_dtor_entry (rtx symbol, int priority, const char *base,
		      const char *type)
{
  char name[32];
  if (priority != DEFAULT_INIT_PRIORITY)
    snprintf (name, sizeof name, "%s.%d", base, priority);
  else
    snprintf (name, sizeof name, "%s", base);
  fprintf (asm_out_file, "\t.section\t%s,\"aw\",@%s\n", name, type);
  in_section = NULL;
  assemble_integer (symbol, 3, BITS_PER_UNIT, 1);
}

static void
ez80_asm_constructor (rtx symbol, int priority)
{
  ez80_ctor_dtor_entry (symbol, priority, ".init_array", "init_array");
}

static void
ez80_asm_destructor (rtx symbol, int priority)
{
  ez80_ctor_dtor_entry (symbol, priority, ".fini_array", "fini_array");
}

static bool
ez80_assemble_integer (rtx x, unsigned int size, int aligned_p)
{
  if (size == 3)
    {
      fputs ("\td24\t", asm_out_file);
      output_addr_const (asm_out_file, x);
      fputc ('\n', asm_out_file);
      return true;
    }
  /* Wider than a word: varasm would split into 3-byte subregs, which
     fails for sizes that are not multiples of 3.  Emit integer constants
     ourselves as little-endian d24 chunks followed by single bytes.  */
  if (size > 3 && CONST_SCALAR_INT_P (x))
    {
      wide_int w = wi::shwi (0, size * BITS_PER_UNIT);
      if (CONST_INT_P (x))
	w = wi::shwi (INTVAL (x), size * BITS_PER_UNIT);
      else
	w = wide_int::from (rtx_mode_t (x, int_mode_for_size
					   (size * BITS_PER_UNIT, 0).require ()),
			    size * BITS_PER_UNIT, SIGNED);
      unsigned int i = 0;
      for (; i + 3 <= size; i += 3)
	fprintf (asm_out_file, "\td24\t%lu\n",
		 (unsigned long) wi::extract_uhwi (w, i * 8, 24));
      for (; i < size; i++)
	fprintf (asm_out_file, "\tdb\t%lu\n",
		 (unsigned long) wi::extract_uhwi (w, i * 8, 8));
      return true;
    }
  /* Symbolic value in a wider object (e.g. (long)&sym): low 3 bytes hold
     the address, the rest are zero.  */
  if (size > 3 && size <= 8)
    {
      fputs ("\td24\t", asm_out_file);
      output_addr_const (asm_out_file, x);
      fputc ('\n', asm_out_file);
      for (unsigned int i = 3; i < size; i++)
	fputs ("\tdb\t0\n", asm_out_file);
      return true;
    }
  return default_assemble_integer (x, size, aligned_p);
}

void
ez80_output_ascii (FILE *f, const char *str, int len)
{
  for (int i = 0; i < len; i++)
    {
      if (i % 16 == 0)
	fputs (i ? "\n\tdb\t" : "\tdb\t", f);
      else
	fputc (',', f);
      fprintf (f, "%u", (unsigned char) str[i]);
    }
  if (len)
    fputc ('\n', f);
}

static void
ez80_file_start (void)
{
  default_file_start ();
  fputs ("\t.assume\tADL = 1\n", asm_out_file);
}

/* ---------------------------------------------------------------------- */
/* Costs.                                                                  */

static bool
ez80_rtx_costs (rtx x, machine_mode mode, int, int, int *total, bool speed)
{
  int code = GET_CODE (x);
  switch (code)
    {
    case CONST_INT:
      *total = INTVAL (x) == 0 ? 0 : (mode == QImode ? 1 : 2);
      return true;
    case CONST:
    case SYMBOL_REF:
    case LABEL_REF:
      *total = 2;
      return true;
    case MEM:
      *total = COSTS_N_INSNS (1);
      return false;
    case PLUS:
    case MINUS:
    case NEG:
    case NOT:
      *total = COSTS_N_INSNS (1);
      return false;
    case AND:
    case IOR:
    case XOR:
      *total = mode == QImode ? COSTS_N_INSNS (1) : COSTS_N_INSNS (3);
      return false;
    case MULT:
      *total = mode == QImode ? COSTS_N_INSNS (2)
	       : speed ? COSTS_N_INSNS (12) : COSTS_N_INSNS (2);
      return false;
    case DIV:
    case UDIV:
    case MOD:
    case UMOD:
      /* Kept cheap on purpose: the multiply-by-reciprocal expansion of
	 division by a constant needs a double-width mode, which 24-bit
	 values do not have.  */
      *total = COSTS_N_INSNS (2);
      return false;
    case ASHIFT:
    case LSHIFTRT:
    case ASHIFTRT:
      if (CONST_INT_P (XEXP (x, 1)) && code == ASHIFT
	  && INTVAL (XEXP (x, 1)) <= 4)
	*total = COSTS_N_INSNS (INTVAL (XEXP (x, 1)));
      else
	*total = speed ? COSTS_N_INSNS (8) : COSTS_N_INSNS (2);
      return false;
    case ZERO_EXTEND:
    case SIGN_EXTEND:
      *total = COSTS_N_INSNS (2);
      return false;
    default:
      return false;
    }
}

static int
ez80_address_cost (rtx x, machine_mode, addr_space_t, bool)
{
  if (REG_P (x))
    return 0;
  if (GET_CODE (x) == PLUS)
    return 1;
  return 2;
}

static int
ez80_register_move_cost (machine_mode mode, reg_class_t from, reg_class_t to)
{
  if (mode == QImode)
    return 2;
  /* Pair to pair moves are PUSH/POP or LEA.  */
  (void) from; (void) to;
  return 3;
}

static int
ez80_memory_move_cost (machine_mode, reg_class_t, bool)
{
  return 5;
}

/* CEdev: float and double are both IEEE single; long double is double.  */
static machine_mode
ez80_c_mode_for_floating_type (enum tree_index ti)
{
  if (ti == TI_DOUBLE_TYPE)
    return SFmode;
  if (ti == TI_LONG_DOUBLE_TYPE)
    return DFmode;
  return default_mode_for_floating_type (ti);
}

/* ---------------------------------------------------------------------- */


/* Implement TARGET_CANNOT_SUBSTITUTE_MEM_EQUIV_P.  Only IY can serve as a
   pointer base for multi-byte accesses (IX is the frame pointer), so
   substituting a pointer-based memory equivalence into a move whose other
   operand is also pointer-based memory needs IY twice at once and LRA
   cannot recover.  Allow only absolute and frame-relative equivalences.  */
static bool
ez80_cannot_substitute_mem_equiv_p (rtx mem)
{
  rtx addr = XEXP (mem, 0);
  if (GET_CODE (addr) == PLUS && CONST_INT_P (XEXP (addr, 1)))
    addr = XEXP (addr, 0);
  if (CONSTANT_P (addr))
    return false;
  if (REG_P (addr)
      && (REGNO (addr) == FRAME_POINTER_REGNUM
	  || REGNO (addr) == ARG_POINTER_REGNUM
	  || REGNO (addr) == HARD_FRAME_POINTER_REGNUM
	  || REGNO (addr) == STACK_POINTER_REGNUM))
    return false;
  return true;
}

#undef  TARGET_C_MODE_FOR_FLOATING_TYPE
#define TARGET_C_MODE_FOR_FLOATING_TYPE ez80_c_mode_for_floating_type
#undef  TARGET_HARD_REGNO_NREGS
#undef TARGET_CAN_USE_DOLOOP_P
#define TARGET_CAN_USE_DOLOOP_P ez80_can_use_doloop_p
#define TARGET_HARD_REGNO_NREGS ez80_hard_regno_nregs
#undef  TARGET_HARD_REGNO_MODE_OK
#define TARGET_HARD_REGNO_MODE_OK ez80_hard_regno_mode_ok
#undef  TARGET_SCALAR_MODE_SUPPORTED_P
#define TARGET_SCALAR_MODE_SUPPORTED_P ez80_scalar_mode_supported_p
#undef  TARGET_MODES_TIEABLE_P
#define TARGET_MODES_TIEABLE_P ez80_modes_tieable_p
#undef  TARGET_CLASS_LIKELY_SPILLED_P
#define TARGET_CLASS_LIKELY_SPILLED_P ez80_class_likely_spilled_p
#undef  TARGET_SMALL_REGISTER_CLASSES_FOR_MODE_P
#define TARGET_SMALL_REGISTER_CLASSES_FOR_MODE_P \
  ez80_small_register_classes_for_mode_p

#undef  TARGET_LEGITIMATE_ADDRESS_P
#define TARGET_LEGITIMATE_ADDRESS_P ez80_legitimate_address_p

#undef  TARGET_FUNCTION_ARG
#define TARGET_FUNCTION_ARG ez80_function_arg
#undef  TARGET_FUNCTION_ARG_ADVANCE
#define TARGET_FUNCTION_ARG_ADVANCE ez80_function_arg_advance
#undef  TARGET_FUNCTION_ARG_ROUND_BOUNDARY
#define TARGET_FUNCTION_ARG_ROUND_BOUNDARY ez80_function_arg_round_boundary
#undef  TARGET_FUNCTION_VALUE
#define TARGET_FUNCTION_VALUE ez80_function_value
#undef  TARGET_LIBCALL_VALUE
#define TARGET_LIBCALL_VALUE ez80_libcall_value
#undef  TARGET_FUNCTION_VALUE_REGNO_P
#define TARGET_FUNCTION_VALUE_REGNO_P ez80_function_value_regno_p
#undef  TARGET_GIMPLIFY_VA_ARG_EXPR
#define TARGET_GIMPLIFY_VA_ARG_EXPR ez80_gimplify_va_arg_expr
#undef  TARGET_RETURN_IN_MEMORY
#define TARGET_RETURN_IN_MEMORY ez80_return_in_memory
#undef  TARGET_FRAME_POINTER_REQUIRED
#define TARGET_FRAME_POINTER_REQUIRED hook_bool_void_true

#undef  TARGET_OPTION_OVERRIDE
#define TARGET_OPTION_OVERRIDE ez80_option_override
#undef  TARGET_OVERRIDE_OPTIONS_AFTER_CHANGE
#define TARGET_OVERRIDE_OPTIONS_AFTER_CHANGE ez80_override_options_after_change

#undef  TARGET_PRINT_OPERAND
#define TARGET_PRINT_OPERAND ez80_print_operand
#undef  TARGET_PRINT_OPERAND_ADDRESS
#define TARGET_PRINT_OPERAND_ADDRESS ez80_print_operand_address
/* CEdev's crt0 runs .init_array/.fini_array, not .ctors/.dtors.  */
#undef  TARGET_ASM_CONSTRUCTOR
#define TARGET_ASM_CONSTRUCTOR ez80_asm_constructor
#undef  TARGET_ASM_DESTRUCTOR
#define TARGET_ASM_DESTRUCTOR ez80_asm_destructor
#undef  TARGET_ASM_FINAL_POSTSCAN_INSN
#define TARGET_ASM_FINAL_POSTSCAN_INSN ez80_asm_final_postscan_insn
#undef  TARGET_CANNOT_SUBSTITUTE_MEM_EQUIV_P
#define TARGET_CANNOT_SUBSTITUTE_MEM_EQUIV_P ez80_cannot_substitute_mem_equiv_p

#undef  TARGET_MANGLE_DECL_ASSEMBLER_NAME
#define TARGET_MANGLE_DECL_ASSEMBLER_NAME ez80_mangle_decl_assembler_name
#undef  TARGET_REF_MAY_ALIAS_ERRNO
#define TARGET_REF_MAY_ALIAS_ERRNO ez80_ref_may_alias_errno
#undef  TARGET_MEMBER_TYPE_FORCES_BLK
#define TARGET_MEMBER_TYPE_FORCES_BLK ez80_member_type_forces_blk
#undef  TARGET_ATTRIBUTE_TABLE
#define TARGET_ATTRIBUTE_TABLE ez80_attribute_table
#undef  TARGET_FNTYPE_ABI
#define TARGET_FNTYPE_ABI ez80_fntype_abi
#undef  TARGET_INSN_CALLEE_ABI
#define TARGET_INSN_CALLEE_ABI ez80_insn_callee_abi
#undef  TARGET_C_BITINT_TYPE_INFO
#define TARGET_C_BITINT_TYPE_INFO ez80_c_bitint_type_info
#undef  TARGET_INIT_BUILTINS
#define TARGET_INIT_BUILTINS ez80_init_builtins
#undef  TARGET_BUILTIN_DECL
#define TARGET_BUILTIN_DECL ez80_builtin_decl
#undef  TARGET_EXPAND_BUILTIN
#define TARGET_EXPAND_BUILTIN ez80_expand_builtin
#undef  TARGET_ASM_INTEGER
#define TARGET_ASM_INTEGER ez80_assemble_integer
#undef  TARGET_ASM_BYTE_OP
#define TARGET_ASM_BYTE_OP "\tdb\t"
#undef  TARGET_ASM_ALIGNED_HI_OP
#define TARGET_ASM_ALIGNED_HI_OP "\tdw\t"
#undef  TARGET_ASM_ALIGNED_SI_OP
#define TARGET_ASM_ALIGNED_SI_OP "\td32\t"
#undef  TARGET_ASM_UNALIGNED_HI_OP
#define TARGET_ASM_UNALIGNED_HI_OP "\tdw\t"
#undef  TARGET_ASM_UNALIGNED_SI_OP
#define TARGET_ASM_UNALIGNED_SI_OP "\td32\t"
#undef  TARGET_ASM_FILE_START
#define TARGET_ASM_FILE_START ez80_file_start

#undef  TARGET_RTX_COSTS
#define TARGET_RTX_COSTS ez80_rtx_costs
#undef  TARGET_ADDRESS_COST
#define TARGET_ADDRESS_COST ez80_address_cost
#undef  TARGET_REGISTER_MOVE_COST
#define TARGET_REGISTER_MOVE_COST ez80_register_move_cost
#undef  TARGET_MEMORY_MOVE_COST
#define TARGET_MEMORY_MOVE_COST ez80_memory_move_cost

struct gcc_target targetm = TARGET_INITIALIZER;

