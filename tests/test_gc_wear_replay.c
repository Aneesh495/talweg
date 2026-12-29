#include "talweg_types.h"
#include <assert.h>
#include <stdio.h>

extern void *talweg_ats_gc_engine_create(uint32_t, uint32_t, int);
extern void talweg_ats_gc_engine_destroy(void *);
extern void talweg_ats_gc_engine_validate_page(void *, uint32_t);
extern void talweg_ats_gc_engine_invalidate_page(void *, uint32_t);
extern void talweg_ats_gc_engine_reset_block(void *, uint32_t);
extern void talweg_ats_gc_engine_set_policy(void *, int);
extern uint32_t talweg_ats_gc_engine_select_victim(void *);
extern uint32_t talweg_ats_gc_engine_get_valid_count(void *, uint32_t);
extern uint32_t talweg_ats_gc_engine_get_invalid_count(void *, uint32_t);
extern void *talweg_ats_wear_tracker_create(uint32_t, uint32_t);
extern void talweg_ats_wear_tracker_destroy(void *);
extern uint32_t talweg_ats_wear_tracker_record_erase(void *, uint32_t);
extern uint32_t talweg_ats_wear_tracker_get_erase_count(void *, uint32_t);
extern uint32_t talweg_ats_wear_tracker_get_wear_delta(void *);
extern uint32_t talweg_ats_wear_tracker_find_cold_candidate(void *);
extern bool talweg_ats_wear_tracker_needs_static_rebalance(void *);

enum { BLOCKS = 8, STEPS = 256, RUNS = 128 };
enum { EMPTY, LIVE, INVALID };
struct model {
    /* Literal page states, not the engine's occupancy counters. */
    unsigned char pages[BLOCKS][16];
    uint64_t modified[BLOCKS], clock;
    uint32_t wear[BLOCKS], ppb, threshold;
};

static uint32_t sample(uint32_t *state) {
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state >> 12;
}

static void counts(const struct model *m, uint32_t b,
                   uint32_t *live, uint32_t *dead) {
    *live = *dead = 0;
    for (uint32_t p = 0; p < m->ppb; ++p) {
        *live += m->pages[b][p] == LIVE;
        *dead += m->pages[b][p] == INVALID;
    }
}

static uint32_t candidate(const struct model *m, int policy) {
    uint32_t best = TALWEG_INVALID_BLOCK, fallback = 0, max_dead = 0;
    uint64_t best_n = 0, best_d = 1;
    for (uint32_t b = 0; b < BLOCKS; ++b) {
        uint32_t live, dead;
        counts(m, b, &live, &dead);
        if (dead >= max_dead) { max_dead = dead; fallback = b; }
        if (!dead) continue;
        uint64_t n = policy == TALWEG_GC_GREEDY ?
                     dead : (m->ppb - live) * (m->clock - m->modified[b] + 1);
        uint64_t d = policy == TALWEG_GC_GREEDY ? 1 : m->ppb + live;
        if (best == TALWEG_INVALID_BLOCK || n * best_d > best_n * d) {
            best = b;
            best_n = n;
            best_d = d;
        }
    }
    return best == TALWEG_INVALID_BLOCK ? fallback : best;
}

static void verify(const struct model *m, void *gc, void *wear) {
    uint32_t min = m->wear[0], max = min, cold = 0;
    for (uint32_t b = 0; b < BLOCKS; ++b) {
        uint32_t live, dead;
        counts(m, b, &live, &dead);
        assert(live + dead <= m->ppb);
        assert(talweg_ats_gc_engine_get_valid_count(gc, b) == live);
        assert(talweg_ats_gc_engine_get_invalid_count(gc, b) == dead);
        assert(talweg_ats_wear_tracker_get_erase_count(wear, b) == m->wear[b]);
        if (m->wear[b] < min) { min = m->wear[b]; cold = b; }
        if (m->wear[b] > max) max = m->wear[b];
    }
    for (int policy = TALWEG_GC_GREEDY; policy <= TALWEG_GC_CAT; ++policy) {
        talweg_ats_gc_engine_set_policy(gc, policy);
        assert(talweg_ats_gc_engine_select_victim(gc) == candidate(m, policy));
    }
    assert(talweg_ats_wear_tracker_get_wear_delta(wear) == max - min);
    assert(talweg_ats_wear_tracker_find_cold_candidate(wear) == cold);
    assert(talweg_ats_wear_tracker_needs_static_rebalance(wear) ==
           (max - min >= m->threshold));
}

int main(void) {
    unsigned programs = 0, trims = 0, resets = 0, retained = 0;
    for (uint32_t run = 1; run <= RUNS; ++run) {
        uint32_t seed = run;
        struct model m = {0};
        m.clock = 1;
        m.ppb = 1 + run % 16;
        m.threshold = 1 + run % 8;
        void *gc = talweg_ats_gc_engine_create(BLOCKS, m.ppb, TALWEG_GC_GREEDY);
        void *wear = talweg_ats_wear_tracker_create(BLOCKS, m.threshold);
        assert(gc && wear);
        verify(&m, gc, wear);
        for (unsigned step = 0; step < STEPS; ++step) {
            uint32_t b = sample(&seed) % BLOCKS;
            uint32_t p = sample(&seed) % m.ppb;
            unsigned action = sample(&seed) % 4;
            if (action < 2 && m.pages[b][p] == EMPTY) {
                m.pages[b][p] = LIVE;
                m.modified[b] = ++m.clock;
                talweg_ats_gc_engine_validate_page(gc, b);
                ++programs;
            } else if (action == 2 && m.pages[b][p] == LIVE) {
                m.pages[b][p] = INVALID;
                m.modified[b] = ++m.clock;
                talweg_ats_gc_engine_invalidate_page(gc, b);
                ++trims;
            } else if (action == 3) {
                /* This witness performs only a synthetic counter reset.
                 * The independently tracked literal pages must show no live
                 * pages and some invalid pages. Ranking is NOT erase authority. */
                int policy = (int)(sample(&seed) % 3);
                talweg_ats_gc_engine_set_policy(gc, policy);
                b = talweg_ats_gc_engine_select_victim(gc);
                assert(b == candidate(&m, policy));
                uint32_t live, dead;
                counts(&m, b, &live, &dead);
                if (live == 0 && dead > 0) {
                    for (p = 0; p < m.ppb; ++p) m.pages[b][p] = EMPTY;
                    m.modified[b] = 0;
                    ++m.wear[b];
                    talweg_ats_gc_engine_reset_block(gc, b);
                    assert(talweg_ats_wear_tracker_record_erase(wear, b) == m.wear[b]);
                    ++resets;
                } else {
                    ++retained;
                }
            }
            verify(&m, gc, wear);
        }
        talweg_ats_gc_engine_destroy(gc);
        talweg_ats_wear_tracker_destroy(wear);
    }
    assert(programs > 0 && trims > 0 && resets > 0 && retained > 0);
    printf("PASS: %u finite combined steps: %u programs, %u invalidations, %u virtual resets, %u retained candidates.\n",
           RUNS * STEPS, programs, trims, resets, retained);
    return 0;
}
