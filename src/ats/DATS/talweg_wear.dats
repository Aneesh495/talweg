(*
** Talweg: High-Assurance Flash Translation Layer
** Wear-Leveling Dual-Pool Engine Implementation
*)

#define ATS_DYNLOADFLAG 0

#include "share/atspre_staload.hats"
staload "./../SATS/talweg_geom.sats"
staload "./../SATS/talweg_wear.sats"

%{^
#include "talweg_types.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t total_blocks;
    uint32_t delta_threshold;
    uint32_t *erase_counts;
    uint32_t min_erase;
    uint32_t max_erase;
    uint32_t min_count;
    uint64_t min_scan_visits;
    uint64_t total_erases;
} talweg_ats_wear_tracker_t;
uint32_t talweg_c_wear_get_wear_delta(void *p);
uint32_t talweg_c_wear_record_erase(void *p, uint32_t blk);
int talweg_c_wear_needs_static_rebalance(void *p);
uint32_t talweg_c_wear_find_cold_candidate(void *p);
%}

extern fun talweg_c_wear_create (total: uint, thresh: uint): ptr = "mac#talweg_c_wear_create"
extern fun talweg_c_wear_destroy (p: ptr): void = "mac#talweg_c_wear_destroy"
extern fun wear_record_raw (p: ptr, blk: uint): uint = "mac#talweg_c_wear_record_erase"
extern fun talweg_c_wear_total (p: ptr): uint = "mac#talweg_c_wear_total"
extern fun talweg_c_wear_threshold (p: ptr): uint = "mac#talweg_c_wear_threshold"
extern fun talweg_c_wear_set_count (p: ptr, blk: uint, count: uint): void = "mac#talweg_c_wear_set_count"
extern fun talweg_c_wear_set_min (p: ptr, count: uint): void = "mac#talweg_c_wear_set_min"
extern fun talweg_c_wear_get_min_count (p: ptr): uint = "mac#talweg_c_wear_get_min_count"
extern fun talweg_c_wear_set_min_count (p: ptr, count: uint): void = "mac#talweg_c_wear_set_min_count"
extern fun talweg_c_wear_record_min_scan (p: ptr, visits: uint): void = "mac#talweg_c_wear_record_min_scan"
extern fun talweg_c_wear_set_max (p: ptr, count: uint): void = "mac#talweg_c_wear_set_max"
extern fun talweg_c_wear_get_erase_count (p: ptr, blk: uint): uint = "mac#talweg_c_wear_get_erase_count"
extern fun talweg_c_wear_get_min_erase (p: ptr): uint = "mac#talweg_c_wear_get_min_erase"
extern fun talweg_c_wear_get_max_erase (p: ptr): uint = "mac#talweg_c_wear_get_max_erase"
extern fun wear_delta_raw (p: ptr): uint = "mac#talweg_c_wear_get_wear_delta"
extern fun wear_rebalance_raw (p: ptr): bool = "mac#talweg_c_wear_needs_static_rebalance"
extern fun wear_cold_raw (p: ptr): uint = "mac#talweg_c_wear_find_cold_candidate"

assume wear_tracker_vtype = ptr

implement wear_tracker_create (total, thresh) = talweg_c_wear_create (total, thresh)
implement wear_tracker_destroy (wt) = talweg_c_wear_destroy (wt)
implement wear_tracker_record_erase (wt, blk) = wear_record_raw (wt, blk)
implement wear_tracker_get_erase_count (wt, blk) = talweg_c_wear_get_erase_count (wt, blk)
implement wear_tracker_get_min_erase (wt) = talweg_c_wear_get_min_erase (wt)
implement wear_tracker_get_max_erase (wt) = talweg_c_wear_get_max_erase (wt)
implement wear_tracker_get_wear_delta (wt) = wear_delta_raw (wt)
implement wear_tracker_needs_static_rebalance (wt) = wear_rebalance_raw (wt)
implement wear_tracker_find_cold_candidate (wt) = wear_cold_raw (wt)

(* Cached extrema remain valid between bounded virtual erase events.
   Policy and selection are ATS; the C boundary only updates scalar storage. *)
implement wear_record_raw (wt, blk) = let
  val total = talweg_c_wear_total (wt)
  fun count_equal (i: uint, target: uint, acc: uint): uint =
    if i >= total then acc
    else let
      val count = talweg_c_wear_get_erase_count (wt, i)
    in
      count_equal (i + 1U, target, if count = target then acc + 1U else acc)
    end
in
  if blk >= total then 0U
  else let
    val old = talweg_c_wear_get_erase_count (wt, blk)
    val lo = talweg_c_wear_get_min_erase (wt)
    val hi = talweg_c_wear_get_max_erase (wt)
  in
    if old = 4294967295U then old
    else let
      val count = old + 1U
      val () = talweg_c_wear_set_count (wt, blk, count)
      val () = if count > hi then talweg_c_wear_set_max (wt, count) else ()
      val () = if old = lo then let
        val multiplicity = talweg_c_wear_get_min_count (wt)
      in
        if multiplicity > 1U then
          talweg_c_wear_set_min_count (wt, multiplicity - 1U)
        else let
          (* The last old minimum advanced by exactly one. No other
             block can be lower than the newly incremented count. *)
          val peers = count_equal (0U, count, 0U)
          val () = talweg_c_wear_record_min_scan (wt, total)
          val () = talweg_c_wear_set_min (wt, count)
        in
          talweg_c_wear_set_min_count (wt, peers)
        end
      end else ()
    in
      count
    end
  end
end

implement wear_delta_raw (wt) = let
  val lo = talweg_c_wear_get_min_erase (wt)
  val hi = talweg_c_wear_get_max_erase (wt)
in
  if hi >= lo then hi - lo else 0U
end

implement wear_rebalance_raw (wt) =
  if talweg_c_wear_total (wt) = 0U then false
  else wear_delta_raw (wt) >= talweg_c_wear_threshold (wt)

implement wear_cold_raw (wt) = let
  val total = talweg_c_wear_total (wt)
  val lo = talweg_c_wear_get_min_erase (wt)
  fun first (i: uint): uint =
    if i >= total then 4294967295U
    else if talweg_c_wear_get_erase_count (wt, i) = lo then i
    else first (i + 1U)
in
  first (0U)
end

%{
void *talweg_c_wear_create(uint32_t total, uint32_t thresh) {
    if (total == 0) return NULL;
    talweg_ats_wear_tracker_t *wt = (talweg_ats_wear_tracker_t *)calloc(1, sizeof(talweg_ats_wear_tracker_t));
    if (!wt) return NULL;
    wt->total_blocks = total;
    wt->delta_threshold = (thresh > 0) ? thresh : 32;
    wt->erase_counts = (uint32_t *)calloc(total, sizeof(uint32_t));
    if (!wt->erase_counts) {
        free(wt);
        return NULL;
    }
    wt->min_erase = 0;
    wt->max_erase = 0;
    wt->min_count = total;
    wt->min_scan_visits = 0;
    wt->total_erases = 0;
    return (void *)wt;
}

void talweg_c_wear_destroy(void *p) {
    talweg_ats_wear_tracker_t *wt = (talweg_ats_wear_tracker_t *)p;
    if (wt) {
        if (wt->erase_counts) free(wt->erase_counts);
        free(wt);
    }
}

uint32_t talweg_c_wear_total(void *p) {
    talweg_ats_wear_tracker_t *wt = p;
    return wt ? wt->total_blocks : 0;
}

uint32_t talweg_c_wear_threshold(void *p) {
    talweg_ats_wear_tracker_t *wt = p;
    return wt ? wt->delta_threshold : 0;
}

void talweg_c_wear_set_count(void *p, uint32_t blk, uint32_t count) {
    talweg_ats_wear_tracker_t *wt = p;
    wt->erase_counts[blk] = count;
    if (wt->total_erases < UINT64_MAX) ++wt->total_erases;
}

void talweg_c_wear_set_min(void *p, uint32_t count) {
    ((talweg_ats_wear_tracker_t *)p)->min_erase = count;
}

uint32_t talweg_c_wear_get_min_count(void *p) {
    talweg_ats_wear_tracker_t *wt = p;
    return wt ? wt->min_count : 0;
}

void talweg_c_wear_set_min_count(void *p, uint32_t count) {
    ((talweg_ats_wear_tracker_t *)p)->min_count = count;
}

void talweg_c_wear_record_min_scan(void *p, uint32_t visits) {
    talweg_ats_wear_tracker_t *wt = p;
    if (wt->min_scan_visits > UINT64_MAX - visits)
        wt->min_scan_visits = UINT64_MAX;
    else wt->min_scan_visits += visits;
}

uint64_t talweg_c_wear_min_scan_visits(void *p) {
    talweg_ats_wear_tracker_t *wt = p;
    return wt ? wt->min_scan_visits : 0;
}

void talweg_c_wear_set_max(void *p, uint32_t count) {
    ((talweg_ats_wear_tracker_t *)p)->max_erase = count;
}

uint32_t talweg_c_wear_get_erase_count(void *p, uint32_t blk) {
    talweg_ats_wear_tracker_t *wt = (talweg_ats_wear_tracker_t *)p;
    if (!wt || blk >= wt->total_blocks) return 0;
    return wt->erase_counts[blk];
}

uint32_t talweg_c_wear_get_min_erase(void *p) {
    talweg_ats_wear_tracker_t *wt = (talweg_ats_wear_tracker_t *)p;
    return wt ? wt->min_erase : 0;
}

uint32_t talweg_c_wear_get_max_erase(void *p) {
    talweg_ats_wear_tracker_t *wt = (talweg_ats_wear_tracker_t *)p;
    return wt ? wt->max_erase : 0;
}

%}
