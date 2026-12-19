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

;; Constraint definitions for the eZ80.

(define_register_constraint "Ra" "A_REG" "The accumulator A.")
(define_register_constraint "Rb" "BC_REG" "Register pair BC (C for QImode).")
(define_register_constraint "Rd" "DE_REG" "Register pair DE (E for QImode).")
(define_register_constraint "Rh" "HL_REG" "Register pair HL (L for QImode).")
(define_register_constraint "Ry" "IY_REG" "Index register IY.")
(define_register_constraint "Re" "BCDE_REGS" "BC or DE.")
(define_register_constraint "Rl" "HLDE_REGS" "E:UHL, for SImode.")
(define_register_constraint "Rp" "PAIR_REGS" "BC, DE or HL.")
(define_register_constraint "Rq" "QI_REGS" "A, or the low byte of BC/DE/HL.")
(define_register_constraint "Rw" "WIDE_REGS" "BC, DE, HL or IY.")
(define_register_constraint "Rx" "XY_REGS" "IX or IY.")

(define_constraint "Kd"
  "A signed 8-bit displacement."
  (and (match_code "const_int")
       (match_test "IN_RANGE (ival, -128, 127)")))

(define_constraint "Ks"
  "A small nonzero increment, -4..4."
  (and (match_code "const_int")
       (match_test "ival != 0 && IN_RANGE (ival, -4, 4)")))

(define_constraint "K0"
  "The constant zero."
  (and (match_code "const_int")
       (match_test "ival == 0")))

(define_constraint "K1"
  "The constant one (an inlined 16-bit arithmetic right shift)."
  (and (match_code "const_int")
       (match_test "ival == 1")))

(define_constraint "Kr"
  "An inlined 16-bit logical right shift count: 1 or 8."
  (and (match_code "const_int")
       (match_test "ival == 1 || ival == 8")))

(define_constraint "Kl"
  "An inlined 16-bit left shift count: 1..3 or 8..10."
  (and (match_code "const_int")
       (match_test "IN_RANGE (ival, 1, 3) || IN_RANGE (ival, 8, 10)")))

(define_memory_constraint "Qs"
  "Memory addressed by (hl), (ix+d) or (iy+d)."
  (and (match_code "mem")
       (match_test "ez80_simple_mem_p (op)")))

(define_memory_constraint "Qj"
  "Like Qs, but an (ix+d) displacement must be directly encodable."
  (and (match_code "mem")
       (match_test "ez80_near_mem_p (op)")))

(define_memory_constraint "Qn"
  "Memory at an absolute address."
  (and (match_code "mem")
       (match_test "ez80_absolute_mem_p (op)")))

(define_constraint "Kb"
  "An AND mask with no bits above bit 7."
  (and (match_code "const_int")
       (match_test "(ival & 0xffffff) <= 0xff")))

(define_constraint "Kw"
  "An AND mask with no bits above bit 15."
  (and (match_code "const_int")
       (match_test "(ival & 0xffffff) <= 0xffff")))
