#include "talweg_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>

extern void *talweg_ats_wear_tracker_create(uint32_t total, uint32_t thresh);
extern void talweg_ats_wear_tracker_destroy(void *wt);
extern uint32_t talweg_ats_wear_tracker_record_erase(void *wt, uint32_t blk);
extern uint32_t talweg_ats_wear_tracker_get_erase_count(void *wt, uint32_t blk);
extern uint32_t talweg_ats_wear_tracker_get_min_erase(void *wt);
extern uint32_t talweg_ats_wear_tracker_get_max_erase(void *wt);
extern uint32_t talweg_ats_wear_tracker_get_wear_delta(void *wt);
extern bool talweg_ats_wear_tracker_needs_static_rebalance(void *wt);
extern uint32_t talweg_ats_wear_tracker_find_cold_candidate(void *wt);

extern uint32_t talweg_c_wear_get_min_count(void *);
extern uint64_t talweg_c_wear_min_scan_visits(void *);

/* Literal histogram scan, independent of the implementation's cached
 * extrema. Every transition checks all counters, extrema, the first tie
 * and the exact inclusive rebalance boundary. */
static uint32_t rng = 0x6839b001u;
static uint32_t next_sample(void) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static void check_transitions(void) {
    for (uint32_t scenario = 0; scenario < 128; ++scenario) {
        uint32_t n = 1 + scenario % 33;
        uint32_t threshold = scenario % 17;
        uint32_t effective = threshold ? threshold : 32;
        uint32_t counts[33] = {0};
        void *wt = talweg_ats_wear_tracker_create(n, threshold);
        assert(wt != NULL);
        for (uint32_t step = 0; step < 128; ++step) {
            /* Include out-of-range erases to verify that they change nothing. */
            uint32_t block = next_sample() % (n + 2);
            uint32_t expected = block < n ? ++counts[block] : 0;
            assert(talweg_ats_wear_tracker_record_erase(wt, block) == expected);
            uint32_t low = counts[0], high = counts[0], first = 0;
            for (uint32_t i = 0; i < n; ++i) {
                assert(talweg_ats_wear_tracker_get_erase_count(wt, i) == counts[i]);
                if (counts[i] < low) { low = counts[i]; first = i; }
                if (counts[i] > high) high = counts[i];
            }
            uint32_t multiplicity = 0;
            for (uint32_t i = 0; i < n; ++i)
                multiplicity += counts[i] == low;
            assert(talweg_c_wear_get_min_count(wt) == multiplicity);
            assert(talweg_ats_wear_tracker_get_erase_count(wt, n) == 0);
            assert(talweg_ats_wear_tracker_get_min_erase(wt) == low);
            assert(talweg_ats_wear_tracker_get_max_erase(wt) == high);
            assert(talweg_ats_wear_tracker_get_wear_delta(wt) == high - low);
            assert(talweg_ats_wear_tracker_needs_static_rebalance(wt) ==
                   (high - low >= effective));
            assert(talweg_ats_wear_tracker_find_cold_candidate(wt) == first);
        }
        talweg_ats_wear_tracker_destroy(wt);
    }
    assert(talweg_ats_wear_tracker_create(0, 5) == NULL);
    assert(talweg_ats_wear_tracker_record_erase(NULL, 0) == 0);
    assert(talweg_ats_wear_tracker_get_wear_delta(NULL) == 0);
    assert(!talweg_ats_wear_tracker_needs_static_rebalance(NULL));
    assert(talweg_ats_wear_tracker_find_cold_candidate(NULL) == TALWEG_INVALID_BLOCK);
    puts("PASS: 16384 literal wear transitions across 128 virtual scenarios.");
}

static void check_minimum_work(void) {
    enum { N = 256, ROUNDS = 4 };
    void *wt = talweg_ats_wear_tracker_create(N, 12);
    assert(wt != NULL);
    assert(talweg_c_wear_min_scan_visits(wt) == 0);
    for (uint32_t round = 0; round < ROUNDS; ++round) {
        for (uint32_t b = 0; b < N; ++b) {
            assert(talweg_ats_wear_tracker_record_erase(wt, b) == round + 1);
            assert(talweg_ats_wear_tracker_get_min_erase(wt) ==
                   round + (b + 1 == N));
            assert(talweg_c_wear_get_min_count(wt) ==
                   (b + 1 == N ? N : N - b - 1));
            assert(talweg_c_wear_min_scan_visits(wt) ==
                   (uint64_t)N * (round + (b + 1 == N)));
        }
    }
    printf("PASS: %u minimum-peer scan visits across %u virtual erases; literal policy unchanged.\n",
           ROUNDS * N, ROUNDS * N);
    talweg_ats_wear_tracker_destroy(wt);
}

int main(void) {
    printf("=== Test: Wear Leveling Dual-Pool Engine ===\n");

    uint32_t total = 64;
    uint32_t thresh = 10;
    void *wt = talweg_ats_wear_tracker_create(total, thresh);
    assert(wt != NULL);

    /* 1. Initial state: all erase counts 0, delta 0 */
    assert(talweg_ats_wear_tracker_get_min_erase(wt) == 0);
    assert(talweg_ats_wear_tracker_get_max_erase(wt) == 0);
    assert(talweg_ats_wear_tracker_get_wear_delta(wt) == 0);
    assert(talweg_ats_wear_tracker_needs_static_rebalance(wt) == false);

    /* 2. Record erases on a single hot block */
    for (uint32_t i = 1; i <= 9; i++) {
        uint32_t cnt = talweg_ats_wear_tracker_record_erase(wt, 5);
        assert(cnt == i);
        assert(talweg_ats_wear_tracker_get_max_erase(wt) == i);
        assert(talweg_ats_wear_tracker_get_min_erase(wt) == 0);
        assert(talweg_ats_wear_tracker_get_wear_delta(wt) == i);
        assert(talweg_ats_wear_tracker_needs_static_rebalance(wt) == false);
    }

    /* 3. Tenth erase reaches threshold: triggers rebalance invariant */
    talweg_ats_wear_tracker_record_erase(wt, 5);
    assert(talweg_ats_wear_tracker_get_wear_delta(wt) == 10);
    assert(talweg_ats_wear_tracker_needs_static_rebalance(wt) == true);

    /* 4. Find cold block candidate */
    uint32_t cold = talweg_ats_wear_tracker_find_cold_candidate(wt);
    assert(cold != 5);
    assert(talweg_ats_wear_tracker_get_erase_count(wt, cold) == 0);

    /* 5. Elevate erase counts on all other blocks */
    for (uint32_t b = 0; b < total; b++) {
        if (b != 5) {
            for (int k = 0; k < 8; k++) {
                talweg_ats_wear_tracker_record_erase(wt, b);
            }
        }
    }
    assert(talweg_ats_wear_tracker_get_min_erase(wt) == 8);
    assert(talweg_ats_wear_tracker_get_max_erase(wt) == 10);
    assert(talweg_ats_wear_tracker_get_wear_delta(wt) == 2);
    assert(talweg_ats_wear_tracker_needs_static_rebalance(wt) == false);

    talweg_ats_wear_tracker_destroy(wt);
    check_transitions();
    check_minimum_work();
    printf("PASS: All wear leveling engine tests passed.\n");
    return 0;
}
