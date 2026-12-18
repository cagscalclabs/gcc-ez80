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

/* This file should be included last.  */
#include "target-def.h"

/* Register names by mode.  */
static const char *const ez80_qi_names[FIRST_PSEUDO_REGISTER]
  = { "a", "c", "l", "e", "iyl", "ixl", "?", "?", "?" };
static const char *const ez80_hi_names[FIRST_PSEUDO_REGISTER]
  = { "?", "b", "h", "d", "iyh", "ixh", "?", "?", "?" };
static const char *const ez80_wide_names[FIRST_PSEUDO_REGISTER]
  = { "af", "bc", "hl", "de", "iy", "ix", "sp", "?ap", "?fp" };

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
      /* SImode lives in E:UHL (HL plus the low byte of DE), matching
	 the CEdev ABI for `long'.  */
      if (mode == SImode)
	return true;
      /* Fall through.  */
    case EZ80_BC:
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
  return ((m1 == HImode || m1 == PSImode)
	  && (m2 == HImode || m2 == PSImode));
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

static bool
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
      return d >= -128 && d + (size > 4 ? 4 : size) - 1 <= 127;
    }
  if (ez80_absolute_address_p (x))
    return !wide;
  if (ez80_push_address_p (x))
    return true;
  return false;
}

/* MEM with (hl), (ix+d) or (iy+d) addressing (or something the register
   allocator will turn into one).  */
bool
ez80_simple_mem_p (rtx op)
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
      int size = GET_MODE_SIZE (GET_MODE (op));
      return d >= -128 && d + (size > 4 ? 4 : size) - 1 <= 127;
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

static bool
ez80_return_in_memory (const_tree type, const_tree)
{
  HOST_WIDE_INT size = int_size_in_bytes (type);
  if (AGGREGATE_TYPE_P (type) || size < 0)
    return true;
  return size > 4;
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

static void
ez80_option_override (void)
{
  init_machine_status = ez80_init_machine_status;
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
     D  memory operand displaced by +1 (second byte of a HImode store)  */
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
	ez80_print_operand_address (file, GET_MODE (x), addr);
	return;
      }
    case CONST_INT:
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

const char *
ez80_output_movsi (rtx *ops)
{
  rtx dst = ops[0], src = ops[1];
  if (REG_P (dst) && REG_P (src))
    return "";
  if (REG_P (dst) && CONST_INT_P (src))
    {
      HOST_WIDE_INT v = INTVAL (src);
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
  x = force_reg (SImode, x);
  emit_move_insn (bc, simplify_gen_subreg (PSImode, x, SImode, 0));
  emit_move_insn (a, simplify_gen_subreg (QImode, x, SImode, 3));
}

/* Store A:UBC into SImode register DEST.  */
void
ez80_store_abc (rtx dest)
{
  emit_insn (gen_ez80_abc_to_hl ());
  emit_move_insn (dest, gen_rtx_REG (SImode, EZ80_HL));
}

const char *
ez80_output_cbranchsi (rtx_insn *insn, rtx *ops)
{
  enum rtx_code code = GET_CODE (ops[0]);
  bool short_ok = get_attr_length (insn) == 12;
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
static const char *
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
  int len = get_attr_length (insn);
  bool short_ok = (mode == PSImode ? len == 12 : len == 10);

  if (mode == PSImode)
    {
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
	  output_asm_insn ("add\thl, %2", ops);
	}
    }
  else
    {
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

const char *
ez80_output_jump (rtx_insn *insn, rtx)
{
  return get_attr_length (insn) == 2 ? "jr\t%l0" : "jp\t%l0";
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

  if (code == GT || code == LE || code == GTU || code == LEU)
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
  if (mode == PSImode)
    {
      if (!(CONST_INT_P (b) && INTVAL (b) == 0))
	b = force_reg (mode, b);
    }
  else if (!(REG_P (b) || CONST_INT_P (b)
	     || (MEM_P (b) && ez80_simple_mem_p (b))))
    b = force_reg (mode, b);

  rtx cmp = gen_rtx_fmt_ee (code, VOIDmode, a, b);
  rtx label = gen_rtx_LABEL_REF (VOIDmode, ops[3]);
  emit_jump_insn (gen_rtx_SET (pc_rtx,
			       gen_rtx_IF_THEN_ELSE (VOIDmode, cmp, label,
						     pc_rtx)));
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

#undef  TARGET_C_MODE_FOR_FLOATING_TYPE
#define TARGET_C_MODE_FOR_FLOATING_TYPE ez80_c_mode_for_floating_type
#undef  TARGET_HARD_REGNO_NREGS
#define TARGET_HARD_REGNO_NREGS ez80_hard_regno_nregs
#undef  TARGET_HARD_REGNO_MODE_OK
#define TARGET_HARD_REGNO_MODE_OK ez80_hard_regno_mode_ok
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
#undef  TARGET_RETURN_IN_MEMORY
#define TARGET_RETURN_IN_MEMORY ez80_return_in_memory
#undef  TARGET_FRAME_POINTER_REQUIRED
#define TARGET_FRAME_POINTER_REQUIRED hook_bool_void_true

#undef  TARGET_OPTION_OVERRIDE
#define TARGET_OPTION_OVERRIDE ez80_option_override

#undef  TARGET_PRINT_OPERAND
#define TARGET_PRINT_OPERAND ez80_print_operand
#undef  TARGET_PRINT_OPERAND_ADDRESS
#define TARGET_PRINT_OPERAND_ADDRESS ez80_print_operand_address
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

