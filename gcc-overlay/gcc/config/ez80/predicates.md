;; Copyright (C) 2026 The gcc-ez80 contributors.
;;
;; This file is part of GCC.
;;
;; GCC is free software; you can redistribute it and/or modify it
;; under the terms of the GNU General Public License as published by
;; the Free Software Foundation; either version 3, or (at your option)
;; any later version.
;;
;; GCC is distributed in the hope that it will be useful, but WITHOUT
;; ANY WARRANTY; without even the implied warranty of MERCHANTABILITY
;; or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public
;; License for more details.
;;
;; You should have received a copy of the GNU General Public License
;; along with GCC; see the file COPYING3.  If not see
;; <http://www.gnu.org/licenses/>.

;; Predicate definitions for the eZ80.

(define_predicate "ez80_general_operand"
  (ior (match_operand 0 "register_operand")
       (match_operand 0 "immediate_operand")
       (and (match_code "mem")
	    (match_test "ez80_legitimate_mem_p (op, false)"))))

;; Second operand of an accumulator operation: never the accumulator itself
;; (the first operand is already tied to A, so A here cannot be allocated).
(define_predicate "ez80_qi_src_operand"
  (and (match_operand 0 "ez80_general_operand")
       (not (and (match_code "reg")
		 (match_test "REGNO (op) == A_REGNUM
			      && !lra_in_progress && !reload_completed")))))

(define_predicate "ez80_nonimmediate_operand"
  (ior (match_operand 0 "register_operand")
       (and (match_code "mem")
	    (match_test "ez80_legitimate_mem_p (op, false)"))))

(define_predicate "ez80_reg_or_imm_operand"
  (ior (match_operand 0 "register_operand")
       (match_operand 0 "immediate_operand")))

(define_predicate "ez80_call_operand"
  (and (match_code "mem")
       (ior (match_test "GET_CODE (XEXP (op, 0)) == SYMBOL_REF")
	    (match_test "REG_P (XEXP (op, 0))"))))

(define_predicate "ez80_sp_operand"
  (and (match_code "reg")
       (match_test "REGNO (op) == STACK_POINTER_REGNUM")))

(define_predicate "ez80_not_sp_register_operand"
  (and (match_operand 0 "register_operand")
       (not (match_operand 0 "ez80_sp_operand"))))

(define_predicate "ez80_not_sp_nonmemory_operand"
  (and (match_operand 0 "nonmemory_operand")
       (not (match_operand 0 "ez80_sp_operand"))))

(define_predicate "ez80_qi_cmp_operator"
  (match_code "eq,ne,ltu,geu,lt,ge"))

(define_predicate "ez80_wide_cmp_operator"
  (match_code "eq,ne,ltu,geu,lt,ge"))

;; PSImode branches also take x > 0 and x <= 0 (see ez80_output_cbranch).
(define_predicate "ez80_psi_cmp_operator"
  (ior (match_operand 0 "ez80_wide_cmp_operator")
       (and (match_code "gt,le")
	    (match_test "XEXP (op, 1) == const0_rtx"))))

(define_predicate "ez80_small_shift_operand"
  (and (match_code "const_int")
       (match_test "IN_RANGE (INTVAL (op), 1, 4)")))

;; AND masks we expand inline: nothing above bit 15.
(define_predicate "ez80_low_mask_operand"
  (and (match_code "const_int")
       (match_test "(INTVAL (op) & 0xffffff) <= 0xffff")))

(define_predicate "ez80_clear_low_mask_operand"
  (and (match_code "const_int")
       (match_test "(INTVAL (op) & 0xffff00) == 0xffff00
		    && (INTVAL (op) & 0xff) != 0xff")))

(define_predicate "ez80_byte_mask_operand"
  (and (match_code "const_int")
       (match_test "(INTVAL (op) & 0xffffff) <= 0xff")))

(define_predicate "ez80_eq_operator"
  (match_code "eq,ne"))

(define_predicate "ez80_const0_operand"
  (and (match_code "const_int")
       (match_test "INTVAL (op) == 0")))
