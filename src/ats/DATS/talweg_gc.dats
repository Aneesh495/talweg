(*
** Talweg: High-Assurance Flash Translation Layer
** Garbage Collection Policy Engine Implementation
*)

#define ATS_DYNLOADFLAG 0

#include "share/atspre_staload.hats"
staload "./../SATS/talweg_geom.sats"
staload "./../SATS/talweg_gc.sats"

%{^
#include "talweg_types.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t total_blocks;
    uint32_t pages_per_block;
    int policy;
    uint32_t *valid_counts;
    uint32_t *invalid_counts;
    uint64_t *last_mod_time;
    uint64_t logical_clock;
} talweg_ats_gc_t;
uint32_t talweg_c_gc_select_victim(void *p);
%}

extern fun talweg_c_gc_create (total: uint, ppb: uint, policy: int): ptr = "mac#talweg_c_gc_create"
extern fun talweg_c_gc_destroy (p: ptr): void = "mac#talweg_c_gc_destroy"
extern fun talweg_c_gc_invalidate_page (p: ptr, blk: uint): void = "mac#talweg_c_gc_invalidate_page"
extern fun talweg_c_gc_validate_page (p: ptr, blk: uint): void = "mac#talweg_c_gc_validate_page"
extern fun talweg_c_gc_get_invalid_count (p: ptr, blk: uint): uint = "mac#talweg_c_gc_get_invalid_count"
extern fun talweg_c_gc_get_valid_count (p: ptr, blk: uint): uint = "mac#talweg_c_gc_get_valid_count"
extern fun talweg_c_gc_total (p: ptr): uint = "mac#talweg_c_gc_total"
extern fun talweg_c_gc_ppb (p: ptr): uint = "mac#talweg_c_gc_ppb"
extern fun talweg_c_gc_policy (p: ptr): int = "mac#talweg_c_gc_policy"
extern fun talweg_c_gc_age (p: ptr, blk: uint): ullint = "mac#talweg_c_gc_age"
extern fun gc_select_raw (p: ptr): uint = "mac#talweg_c_gc_select_victim"
extern fun talweg_c_gc_reset_block (p: ptr, blk: uint): void = "mac#talweg_c_gc_reset_block"
extern fun talweg_c_gc_set_policy (p: ptr, policy: int): void = "mac#talweg_c_gc_set_policy"

assume gc_engine_vtype = ptr

implement gc_engine_create (total, ppb, policy) = talweg_c_gc_create (total, ppb, policy)
implement gc_engine_destroy (gc) = talweg_c_gc_destroy (gc)
implement gc_engine_invalidate_page (gc, blk) = talweg_c_gc_invalidate_page (gc, blk)
implement gc_engine_validate_page (gc, blk) = talweg_c_gc_validate_page (gc, blk)
implement gc_engine_get_invalid_count (gc, blk) = talweg_c_gc_get_invalid_count (gc, blk)
implement gc_engine_get_valid_count (gc, blk) = talweg_c_gc_get_valid_count (gc, blk)
implement gc_engine_select_victim (gc) = gc_select_raw (gc)

(* Compare nonnegative fractions exactly without cross-product overflow.
   Euclidean quotient/remainder steps invert the ordering at each reciprocal. *)
fun fraction_cmp (a: ullint, b: ullint, c: ullint, d: ullint): int = let
  val aq = a / b
  val cq = c / d
  val ar = a mod b
  val cr = c mod d
in
  if aq < cq then ~1
  else if aq > cq then 1
  else if ar = 0ULL then (if cr = 0ULL then 0 else ~1)
  else if cr = 0ULL then 1
  else 0 - fraction_cmp (b, ar, d, cr)
end

implement gc_compare_fractions (a, b, c, d) =
  if b = 0ULL then ~2
  else if d = 0ULL then ~2
  else fraction_cmp (a, b, c, d)

(* All choices, including the legacy fallback, belong to ATS. C only stores
   counters and returns the raw scalar inputs. A corrupt count or an age
   whose numerator cannot fit in the declared domain fails closed. *)
implement gc_select_raw (gc) = let
  val total = talweg_c_gc_total (gc)
  val ppb = talweg_c_gc_ppb (gc)
  val policy = talweg_c_gc_policy (gc)
  val invalid = 4294967295U
  val maxnum = 18446744073709551615ULL

  fun greedy (i: uint, best: uint, high: uint, fallback: uint): uint =
    if i >= total then (if best = invalid then fallback else best)
    else let
      val v = talweg_c_gc_get_valid_count (gc, i)
      val n = talweg_c_gc_get_invalid_count (gc, i)
    in
      if v > ppb then invalid
      else if n > ppb - v then invalid
      else if n > high then greedy (i + 1U, i, n, i)
      else if n = high then greedy (i + 1U, best, high, i)
      else greedy (i + 1U, best, high, fallback)
    end

  fun benefit (i: uint, best: uint, bn: ullint, bd: ullint,
               fallback: uint, high: uint): uint =
    if i >= total then (if best = invalid then fallback else best)
    else let
      val v = talweg_c_gc_get_valid_count (gc, i)
      val n = talweg_c_gc_get_invalid_count (gc, i)
      val fb = (if n >= high then i else fallback): uint
      val top = (if n >= high then n else high): uint
    in
      if v > ppb then invalid
      else if n > ppb - v then invalid
      else if n = 0U then benefit (i + 1U, best, bn, bd, fb, top)
      else let
        val delta = g0uint2uint_uint_ullint (ppb - v)
        val denom = g0uint2uint_uint_ullint (ppb) + g0uint2uint_uint_ullint (v)
        val age = talweg_c_gc_age (gc, i)
      in
        if age = 0ULL then invalid
        else if delta = 0ULL then invalid
        else if age > maxnum / delta then invalid
        else let
          val num = age * delta
        in
          if best = invalid then benefit (i + 1U, i, num, denom, fb, top)
          else if fraction_cmp (num, denom, bn, bd) > 0 then
            benefit (i + 1U, i, num, denom, fb, top)
          else benefit (i + 1U, best, bn, bd, fb, top)
        end
      end
    end
in
  if total = 0U then invalid
  else if ppb = 0U then invalid
  else if policy = 0 then greedy (0U, invalid, 0U, invalid)
  else benefit (0U, invalid, 0ULL, 1ULL, invalid, 0U)
end
implement gc_engine_reset_block (gc, blk) = talweg_c_gc_reset_block (gc, blk)
implement gc_engine_set_policy (gc, policy) = talweg_c_gc_set_policy (gc, policy)

%{
void *talweg_c_gc_create(uint32_t total, uint32_t ppb, int policy) {
    if (total == 0 || ppb == 0) return NULL;
    talweg_ats_gc_t *gc = (talweg_ats_gc_t *)calloc(1, sizeof(talweg_ats_gc_t));
    if (!gc) return NULL;

    gc->total_blocks = total;
    gc->pages_per_block = ppb;
    gc->policy = policy;
    gc->valid_counts = (uint32_t *)calloc(total, sizeof(uint32_t));
    gc->invalid_counts = (uint32_t *)calloc(total, sizeof(uint32_t));
    gc->last_mod_time = (uint64_t *)calloc(total, sizeof(uint64_t));

    if (!gc->valid_counts || !gc->invalid_counts || !gc->last_mod_time) {
        if (gc->valid_counts) free(gc->valid_counts);
        if (gc->invalid_counts) free(gc->invalid_counts);
        if (gc->last_mod_time) free(gc->last_mod_time);
        free(gc);
        return NULL;
    }
    gc->logical_clock = 1;
    return (void *)gc;
}

void talweg_c_gc_destroy(void *p) {
    talweg_ats_gc_t *gc = (talweg_ats_gc_t *)p;
    if (gc) {
        if (gc->valid_counts) free(gc->valid_counts);
        if (gc->invalid_counts) free(gc->invalid_counts);
        if (gc->last_mod_time) free(gc->last_mod_time);
        free(gc);
    }
}

void talweg_c_gc_invalidate_page(void *p, uint32_t blk) {
    talweg_ats_gc_t *gc = (talweg_ats_gc_t *)p;
    if (!gc || blk >= gc->total_blocks) return;
    if (gc->valid_counts[blk] > 0) {
        gc->valid_counts[blk]--;
    }
    gc->invalid_counts[blk]++;
    gc->last_mod_time[blk] = ++gc->logical_clock;
}

void talweg_c_gc_validate_page(void *p, uint32_t blk) {
    talweg_ats_gc_t *gc = (talweg_ats_gc_t *)p;
    if (!gc || blk >= gc->total_blocks) return;
    gc->valid_counts[blk]++;
    gc->last_mod_time[blk] = ++gc->logical_clock;
}

uint32_t talweg_c_gc_get_invalid_count(void *p, uint32_t blk) {
    talweg_ats_gc_t *gc = (talweg_ats_gc_t *)p;
    if (!gc || blk >= gc->total_blocks) return 0;
    return gc->invalid_counts[blk];
}

uint32_t talweg_c_gc_get_valid_count(void *p, uint32_t blk) {
    talweg_ats_gc_t *gc = (talweg_ats_gc_t *)p;
    if (!gc || blk >= gc->total_blocks) return 0;
    return gc->valid_counts[blk];
}

/* Scalar access only. Selection and score comparisons are compiled ATS. */
uint32_t talweg_c_gc_total(void *p) {
    talweg_ats_gc_t *gc = (talweg_ats_gc_t *)p;
    return gc ? gc->total_blocks : 0;
}
uint32_t talweg_c_gc_ppb(void *p) {
    talweg_ats_gc_t *gc = (talweg_ats_gc_t *)p;
    return gc ? gc->pages_per_block : 0;
}
int talweg_c_gc_policy(void *p) {
    talweg_ats_gc_t *gc = (talweg_ats_gc_t *)p;
    return gc ? gc->policy : 0;
}
unsigned long long talweg_c_gc_age(void *p, uint32_t blk) {
    talweg_ats_gc_t *gc = (talweg_ats_gc_t *)p;
    if (!gc || blk >= gc->total_blocks) return 0;
    if (gc->last_mod_time[blk] > gc->logical_clock) return 0;
    uint64_t age = gc->logical_clock - gc->last_mod_time[blk];
    if (age == UINT64_MAX) return 0;
    return (unsigned long long)(age + 1);
}

void talweg_c_gc_reset_block(void *p, uint32_t blk) {
    talweg_ats_gc_t *gc = (talweg_ats_gc_t *)p;
    if (!gc || blk >= gc->total_blocks) return;
    gc->valid_counts[blk] = 0;
    gc->invalid_counts[blk] = 0;
    gc->last_mod_time[blk] = 0;
}

void talweg_c_gc_set_policy(void *p, int policy) {
    talweg_ats_gc_t *gc = (talweg_ats_gc_t *)p;
    if (gc) gc->policy = policy;
}
%}
