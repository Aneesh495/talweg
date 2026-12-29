#include "talweg_types.h"
#include <assert.h>
#include <stdio.h>

extern void *talweg_ats_gc_engine_create(uint32_t, uint32_t, int);
extern void talweg_ats_gc_engine_destroy(void *);
extern uint32_t talweg_ats_gc_engine_get_valid_count(void *, uint32_t);
extern uint32_t talweg_ats_gc_engine_get_invalid_count(void *, uint32_t);
extern unsigned long long talweg_c_gc_age(void *, uint32_t);
extern void *talweg_ats_wear_tracker_create(uint32_t, uint32_t);
extern void talweg_ats_wear_tracker_destroy(void *);
extern uint32_t talweg_ats_wear_tracker_get_erase_count(void *, uint32_t);
extern int talweg_ats_preview_step(void *, void *, uint32_t, uint32_t);

static void check(void *g, void *w, uint32_t v, uint32_t d, uint32_t e,
                  unsigned long long age) {
    assert(talweg_ats_gc_engine_get_valid_count(g, 0) == v);
    assert(talweg_ats_gc_engine_get_invalid_count(g, 0) == d);
    assert(talweg_ats_wear_tracker_get_erase_count(w, 0) == e);
    assert(talweg_c_gc_age(g, 0) == age);
}

int main(void) {
    void *gc = talweg_ats_gc_engine_create(1, 1, TALWEG_GC_GREEDY);
    void *wear = talweg_ats_wear_tracker_create(1, 1);
    void *mismatch = talweg_ats_wear_tracker_create(2, 1);
    assert(gc && wear && mismatch);
    check(gc, wear, 0, 0, 0, 2);
    assert(talweg_ats_preview_step(gc, mismatch, 0, 0) == 1);
    assert(talweg_ats_preview_step(gc, wear, 0, 1) == 1);
    assert(talweg_ats_preview_step(gc, wear, 99, 0) == 2);
    assert(talweg_ats_preview_step(gc, wear, 1, 0) == 2);
    assert(talweg_ats_preview_step(gc, wear, 2, 0) == 2);
    check(gc, wear, 0, 0, 0, 2);
    assert(talweg_ats_preview_step(gc, wear, 0, 0) == 0);
    assert(talweg_ats_preview_step(gc, wear, 2, 0) == 2);
    assert(talweg_ats_preview_step(gc, wear, 0, 0) == 2);
    check(gc, wear, 1, 0, 0, 1);
    assert(talweg_ats_preview_step(gc, wear, 1, 0) == 0);
    assert(talweg_ats_preview_step(gc, wear, 1, 0) == 2);
    assert(talweg_ats_preview_step(gc, wear, 0, 0) == 2);
    check(gc, wear, 0, 1, 0, 1);
    assert(talweg_ats_preview_step(gc, wear, 2, 0) == 0);
    assert(talweg_ats_preview_step(gc, wear, 2, 0) == 2);
    check(gc, wear, 0, 0, 1, 4);
    assert(talweg_ats_preview_step(gc, wear, 0, 0) == 0);
    check(gc, wear, 1, 0, 1, 1);
    talweg_ats_gc_engine_destroy(gc);
    talweg_ats_wear_tracker_destroy(wear);
    talweg_ats_wear_tracker_destroy(mismatch);
    puts("PASS: native preview state validation rejects invalid events without mutation.");
    return 0;
}
