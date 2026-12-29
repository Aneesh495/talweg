#include "talweg_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>

extern void *talweg_ats_gc_engine_create(uint32_t total, uint32_t ppb, int policy);
extern void talweg_ats_gc_engine_destroy(void *gc);
extern void talweg_ats_gc_engine_invalidate_page(void *gc, uint32_t blk);
extern void talweg_ats_gc_engine_validate_page(void *gc, uint32_t blk);
extern uint32_t talweg_ats_gc_engine_get_invalid_count(void *gc, uint32_t blk);
extern uint32_t talweg_ats_gc_engine_get_valid_count(void *gc, uint32_t blk);
extern uint32_t talweg_ats_gc_engine_select_victim(void *gc);
extern void talweg_ats_gc_engine_reset_block(void *gc, uint32_t blk);
extern void talweg_ats_gc_engine_set_policy(void *gc, int policy);
extern int talweg_ats_gc_compare_fractions(unsigned long long, unsigned long long,
                                           unsigned long long, unsigned long long);

static uint32_t step(uint32_t *seed) {
    *seed = *seed * 1664525u + 1013904223u;
    return *seed;
}

/* Independent small synthetic replay: literal state and cross products. */
static void check_candidate_replay(void) {
    for (uint32_t trial = 1; trial <= 4096; ++trial) {
        uint32_t seed = trial;
        const uint32_t ppb = 1u + (step(&seed) % 16u);
        const uint32_t total = 8;
        uint32_t valid[8] = {0}, invalid[8] = {0};
        uint64_t last[8] = {0}, clock = 1;
        void *gc = talweg_ats_gc_engine_create(total, ppb, TALWEG_GC_GREEDY);
        assert(gc);
        uint32_t start = step(&seed) % total;
        uint32_t stride = 2u * (step(&seed) % 4u) + 1u;
        for (uint32_t j = 0; j < total; ++j) {
            uint32_t i = (start + stride * j) % total;
            uint32_t occupied = step(&seed) % (ppb + 1);
            invalid[i] = step(&seed) % (occupied + 1);
            valid[i] = occupied - invalid[i];
            for (uint32_t k = 0; k < occupied; ++k) {
                talweg_ats_gc_engine_validate_page(gc, i);
                last[i] = ++clock;
            }
            for (uint32_t k = 0; k < invalid[i]; ++k) {
                talweg_ats_gc_engine_invalidate_page(gc, i);
                last[i] = ++clock;
            }
            assert(talweg_ats_gc_engine_get_invalid_count(gc, i) == invalid[i]);
            assert(talweg_ats_gc_engine_get_valid_count(gc, i) == valid[i]);
        }
        uint32_t best_greedy = TALWEG_INVALID_BLOCK, best_cb = TALWEG_INVALID_BLOCK, fallback = 0, high = 0;
        uint64_t bn = 0, bd = 1;
        for (uint32_t i = 0; i < total; ++i) {
            if (invalid[i] > high) best_greedy = i;
            if (invalid[i] >= high) { high = invalid[i]; fallback = i; }
            if (invalid[i] == 0) continue;
            uint64_t n = (ppb - valid[i]) * (clock - last[i] + 1);
            uint64_t d = ppb + valid[i];
            if (best_cb == TALWEG_INVALID_BLOCK || n * bd > bn * d) {
                best_cb = i; bn = n; bd = d;
            }
        }
        assert(talweg_ats_gc_engine_select_victim(gc) ==
               (best_greedy == TALWEG_INVALID_BLOCK ? fallback : best_greedy));
        talweg_ats_gc_engine_set_policy(gc, TALWEG_GC_COST_BENEFIT);
        assert(talweg_ats_gc_engine_select_victim(gc) ==
               (best_cb == TALWEG_INVALID_BLOCK ? fallback : best_cb));
        talweg_ats_gc_engine_set_policy(gc, TALWEG_GC_CAT);
        assert(talweg_ats_gc_engine_select_victim(gc) ==
               (best_cb == TALWEG_INVALID_BLOCK ? fallback : best_cb));
        talweg_ats_gc_engine_destroy(gc);
    }
    puts("PASS: 4096 literal native greedy/cost-benefit/CAT candidate replays");
}

static void check_fraction_order(void) {
    uint32_t seed = 42;
    for (uint32_t i = 0; i < 2048; ++i) {
        uint64_t a = ((uint64_t)step(&seed) << 32); a |= step(&seed);
        uint64_t b = ((uint64_t)step(&seed) << 32); b |= step(&seed); b |= 1;
        uint64_t c = ((uint64_t)step(&seed) << 32); c |= step(&seed);
        uint64_t d = ((uint64_t)step(&seed) << 32); d |= step(&seed); d |= 1;
        __uint128_t x = (__uint128_t)a * d, y = (__uint128_t)c * b;
        int expected = x < y ? -1 : x > y ? 1 : 0;
        assert(talweg_ats_gc_compare_fractions(a,b,c,d) == expected);
        assert(talweg_ats_gc_compare_fractions(a,b,a,b) == 0);
    }
    assert(talweg_ats_gc_compare_fractions(UINT64_MAX, UINT64_MAX-1,
                                           UINT64_MAX-1, UINT64_MAX-2) == -1);
    assert(talweg_ats_gc_compare_fractions(1,0,1,1) == -2);
    assert(talweg_ats_gc_compare_fractions(1,1,1,0) == -2);
    puts("PASS: 4096 exact full-width fraction and tie controls; zero denominator rejected");
}

int main(void) {
    printf("=== Test: Garbage Collection Victim Selection ===\n");

    uint32_t total = 32;
    uint32_t ppb = 64;

    /* 1. Greedy policy test */
    void *gc = talweg_ats_gc_engine_create(total, ppb, TALWEG_GC_GREEDY);
    assert(gc != NULL);

    /* Fill block 3 with 20 invalid pages */
    for (int i = 0; i < 20; i++) {
        talweg_ats_gc_engine_invalidate_page(gc, 3);
    }
    assert(talweg_ats_gc_engine_get_invalid_count(gc, 3) == 20);

    /* Fill block 7 with 45 invalid pages */
    for (int i = 0; i < 45; i++) {
        talweg_ats_gc_engine_invalidate_page(gc, 7);
    }
    assert(talweg_ats_gc_engine_get_invalid_count(gc, 7) == 45);

    /* Fill block 10 with 10 invalid pages */
    for (int i = 0; i < 10; i++) {
        talweg_ats_gc_engine_invalidate_page(gc, 10);
    }

    /* Greedy must select block 7 */
    uint32_t victim = talweg_ats_gc_engine_select_victim(gc);
    assert(victim == 7);

    /* Reset block 7 and re-check */
    talweg_ats_gc_engine_reset_block(gc, 7);
    assert(talweg_ats_gc_engine_get_invalid_count(gc, 7) == 0);
    victim = talweg_ats_gc_engine_select_victim(gc);
    assert(victim == 3);

    /* 2. Switch to Cost-Benefit policy */
    talweg_ats_gc_engine_set_policy(gc, TALWEG_GC_COST_BENEFIT);
    victim = talweg_ats_gc_engine_select_victim(gc);
    assert(victim != TALWEG_INVALID_BLOCK);

    talweg_ats_gc_engine_destroy(gc);

    /* Legacy empty fallback is the last block, explicitly retained. */
    gc = talweg_ats_gc_engine_create(3, 4, TALWEG_GC_GREEDY);
    assert(gc);
    assert(talweg_ats_gc_engine_select_victim(gc) == 2);
    talweg_ats_gc_engine_set_policy(gc, TALWEG_GC_COST_BENEFIT);
    assert(talweg_ats_gc_engine_select_victim(gc) == 2);
    /* Inconsistent occupancy must fail closed rather than choose a victim. */
    for (uint32_t i = 0; i < 5; ++i) talweg_ats_gc_engine_invalidate_page(gc, 0);
    assert(talweg_ats_gc_engine_select_victim(gc) == TALWEG_INVALID_BLOCK);
    talweg_ats_gc_engine_set_policy(gc, TALWEG_GC_GREEDY);
    assert(talweg_ats_gc_engine_select_victim(gc) == TALWEG_INVALID_BLOCK);
    talweg_ats_gc_engine_destroy(gc);
    check_candidate_replay();
    check_fraction_order();
    printf("PASS: All garbage collection policy tests passed.\n");
    return 0;
}
