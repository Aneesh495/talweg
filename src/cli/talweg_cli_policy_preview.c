#include "talweg_types.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

extern void *talweg_ats_gc_engine_create(uint32_t, uint32_t, int);
extern void talweg_ats_gc_engine_destroy(void *);
extern void talweg_ats_gc_engine_set_policy(void *, int);
extern uint32_t talweg_ats_gc_engine_select_victim(void *);
extern uint32_t talweg_ats_gc_engine_get_valid_count(void *, uint32_t);
extern uint32_t talweg_ats_gc_engine_get_invalid_count(void *, uint32_t);
extern unsigned long long talweg_c_gc_age(void *, uint32_t);
extern void *talweg_ats_wear_tracker_create(uint32_t, uint32_t);
extern void talweg_ats_wear_tracker_destroy(void *);
extern uint32_t talweg_ats_wear_tracker_get_erase_count(void *, uint32_t);
extern uint32_t talweg_ats_wear_tracker_get_min_erase(void *);
extern uint32_t talweg_ats_wear_tracker_get_max_erase(void *);
extern uint32_t talweg_ats_wear_tracker_get_wear_delta(void *);
extern uint32_t talweg_ats_wear_tracker_find_cold_candidate(void *);
extern bool talweg_ats_wear_tracker_needs_static_rebalance(void *);
extern int talweg_ats_preview_step(void *, void *, uint32_t, uint32_t);

enum { MAX_BLOCKS = 64, MAX_PAGES = 4096, MAX_THRESHOLD = 4096, MAX_EVENTS = 4096 };

/* Decimal input only, bounded before multiplication. No files or sockets. */
static bool uint_arg(const char *s, uint32_t max, uint32_t *out) {
    uint32_t n = 0;
    if (!*s) return false;
    for (; *s; ++s) {
        if (*s < '0' || *s > '9') return false;
        uint32_t d = (uint32_t)(*s - '0');
        if (d > max || n > (max - d) / 10) return false;
        n = n * 10 + d;
    }
    *out = n;
    return true;
}

int cmd_policy_preview(int argc, char **argv) {
    if (argc == 1 && (!strcmp(argv[0], "--help") || !strcmp(argv[0], "-h"))) {
        puts("Usage: talweg policy-preview BLOCKS PAGES THRESHOLD [program:B|invalidate:B|erase:B ...]");
        puts("Bounds: 1-64 blocks, 1-4096 pages and threshold, at most 4096 synthetic events.");
        puts("Prints a deterministic JSON snapshot; no media, socket, or actual erase authority.");
        return 0;
    }
    uint32_t count, pages, threshold;
    if (argc < 3 || argc - 3 > MAX_EVENTS ||
        !uint_arg(argv[0], MAX_BLOCKS, &count) || !count ||
        !uint_arg(argv[1], MAX_PAGES, &pages) || !pages ||
        !uint_arg(argv[2], MAX_THRESHOLD, &threshold) || !threshold) {
        fprintf(stderr, "policy-preview: expected BLOCKS (1-64) PAGES (1-4096) THRESHOLD (1-4096) [program:B|invalidate:B|erase:B ...], max 4096 events\n");
        return 1;
    }

    void *gc = talweg_ats_gc_engine_create(count, pages, TALWEG_GC_GREEDY);
    void *wear = talweg_ats_wear_tracker_create(count, threshold);
    int rc = 1;
    if (!gc || !wear) {
        fprintf(stderr, "policy-preview: allocation failed\n");
        goto done;
    }

    /* Parse then ask the native ATS state validator to apply each event.
     * An invalid event emits no partial receipt. Nothing persists. */
    const char *prefix[] = {"program:", "invalidate:", "erase:"};
    for (int i = 3; i < argc; ++i) {
        uint32_t op, b;
        for (op = 0; op < 3; ++op)
            if (strncmp(argv[i], prefix[op], strlen(prefix[op])) == 0) break;
        if (op == 3 || !uint_arg(argv[i] + strlen(prefix[op]), count - 1, &b) ||
            talweg_ats_preview_step(gc, wear, op, b) != 0) {
            fprintf(stderr, "policy-preview: event %d rejected\n", i - 2);
            goto done;
        }
    }

    uint32_t rank[3];
    for (int i = 0; i < 3; ++i) {
        talweg_ats_gc_engine_set_policy(gc, i);
        rank[i] = talweg_ats_gc_engine_select_victim(gc);
        if (rank[i] >= count) {
            fprintf(stderr, "policy-preview: native ranking rejected state\n");
            goto done;
        }
    }

    printf("{\"schema\":\"talweg-policy-preview-v1\",\"synthetic\":true,"
           "\"pages_per_block\":%" PRIu32 ",\"threshold\":%" PRIu32 ",\"events\":%d,\"blocks\":[",
           pages, threshold, argc - 3);
    bool any_invalid = false;
    for (uint32_t b = 0; b < count; ++b) {
        uint32_t v = talweg_ats_gc_engine_get_valid_count(gc, b);
        uint32_t d = talweg_ats_gc_engine_get_invalid_count(gc, b);
        any_invalid |= d != 0;
        printf("%s{\"id\":%" PRIu32 ",\"valid\":%" PRIu32 ",\"invalid\":%" PRIu32
               ",\"free\":%" PRIu32 ",\"age\":%llu,\"erases\":%" PRIu32 "}",
               b ? "," : "", b, v, d, pages - v - d,
               talweg_c_gc_age(gc, b), talweg_ats_wear_tracker_get_erase_count(wear, b));
    }
    printf("],\"ranking\":{\"greedy\":%" PRIu32 ",\"cost_benefit\":%" PRIu32
           ",\"cat\":%" PRIu32 ",\"has_invalid_pages\":%s},"
           "\"wear\":{\"min\":%" PRIu32 ",\"max\":%" PRIu32 ",\"delta\":%" PRIu32
           ",\"cold_candidate\":%" PRIu32 ",\"needs_rebalance\":%s}}\n",
           rank[0], rank[1], rank[2], any_invalid ? "true" : "false",
           talweg_ats_wear_tracker_get_min_erase(wear), talweg_ats_wear_tracker_get_max_erase(wear),
           talweg_ats_wear_tracker_get_wear_delta(wear), talweg_ats_wear_tracker_find_cold_candidate(wear),
           talweg_ats_wear_tracker_needs_static_rebalance(wear) ? "true" : "false");
    rc = 0;
done:
    if (gc) talweg_ats_gc_engine_destroy(gc);
    if (wear) talweg_ats_wear_tracker_destroy(wear);
    return rc;
}
