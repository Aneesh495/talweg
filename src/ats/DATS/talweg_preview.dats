(*
** Bounded offline policy preview event validation.
** Only synthetic in-memory counters are affected. Rank is never erase authority.
*)
#define ATS_DYNLOADFLAG 0
#include "share/atspre_staload.hats"

%{^
#include "talweg_types.h"
uint32_t talweg_c_gc_total(void *);
uint32_t talweg_c_gc_ppb(void *);
uint32_t talweg_c_gc_get_valid_count(void *, uint32_t);
uint32_t talweg_c_gc_get_invalid_count(void *, uint32_t);
void talweg_c_gc_validate_page(void *, uint32_t);
void talweg_c_gc_invalidate_page(void *, uint32_t);
void talweg_c_gc_reset_block(void *, uint32_t);
uint32_t talweg_c_wear_total(void *);
uint32_t talweg_c_wear_get_erase_count(void *, uint32_t);
uint32_t talweg_c_wear_record_erase(void *, uint32_t);
%}

extern fun gc_total (p: ptr): uint = "mac#talweg_c_gc_total"
extern fun gc_ppb (p: ptr): uint = "mac#talweg_c_gc_ppb"
extern fun gc_valid (p: ptr, b: uint): uint = "mac#talweg_c_gc_get_valid_count"
extern fun gc_invalid (p: ptr, b: uint): uint = "mac#talweg_c_gc_get_invalid_count"
extern fun gc_program (p: ptr, b: uint): void = "mac#talweg_c_gc_validate_page"
extern fun gc_trim (p: ptr, b: uint): void = "mac#talweg_c_gc_invalidate_page"
extern fun gc_reset (p: ptr, b: uint): void = "mac#talweg_c_gc_reset_block"
extern fun wear_total (p: ptr): uint = "mac#talweg_c_wear_total"
extern fun wear_count (p: ptr, b: uint): uint = "mac#talweg_c_wear_get_erase_count"
extern fun wear_erase (p: ptr, b: uint): uint = "mac#talweg_c_wear_record_erase"

(* 0 accepted; 1 out of bounds; 2 invalid state/operation. The caller
   supplies distinct, allocated GC and wear engines; no I/O is performed. *)
extern fun preview_step (gc: ptr, wear: ptr, action: uint, b: uint): int =
  "mac#talweg_ats_preview_step"

implement preview_step (gc, wear, action, b) = let
  val n = gc_total (gc)
  val ppb = gc_ppb (gc)
in
  if b >= n then 1
  else if n <> wear_total (wear) then 1
  else if ppb = 0U then 1
  else let
    val v = gc_valid (gc, b)
    val d = gc_invalid (gc, b)
  in
    if v > ppb then 2
    else if d > ppb - v then 2
    else if action = 0U then
      if d = ppb - v then 2
      else let val () = gc_program (gc, b) in 0 end
    else if action = 1U then
      if v = 0U then 2
      else let val () = gc_trim (gc, b) in 0 end
    else if action = 2U then
      if v <> 0U then 2
      else if d = 0U then 2
      else if wear_count (wear, b) = 4294967295U then 2
      else let
        val () = gc_reset (gc, b)
        val _ = wear_erase (wear, b)
      in 0 end
    else 2
  end
end
