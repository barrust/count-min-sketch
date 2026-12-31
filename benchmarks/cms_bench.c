/* C99 plus POSIX (gettimeofday in timing.h); must come before any include */
#define _POSIX_C_SOURCE 200809L
#include "bench.h"
#include "../src/count_min_sketch.h"

/* Benchmarks for the count-min sketch; built (-O2) and run by `make bench` */

#define NUM_KEYS    1000000
#define EXPORT_PATH "./dist/bench_cms_export.cms"

static char** make_keys(int n, const char* prefix, int width) {
    char** keys = (char**)malloc((size_t)n * sizeof(char*));
    int i;
    for (i = 0; i < n; ++i) {
        keys[i] = (char*)malloc((size_t)width + 32);
        /* pad to `width` digits so key length can be varied */
        snprintf(keys[i], (size_t)width + 32, "%s-%0*llu", prefix, width, (unsigned long long)bench_rand());
    }
    return keys;
}

static void free_keys(char** keys, int n) {
    int i;
    for (i = 0; i < n; ++i)
        free(keys[i]);
    free(keys);
}

int main(void) {
    printf("count-min sketch\n");
    char** keys = make_keys(NUM_KEYS, "key", 8);
    char** missing = make_keys(NUM_KEYS, "missing", 8);
    char** long_keys = make_keys(NUM_KEYS / 4, "a-much-longer-key-prefix", 48);
    int i;

    /* error rate 0.001, confidence 0.99: width 2000, depth 7 */
    CountMinSketch cms;
    cms_init_optimal(&cms, 0.001f, 0.99f);
    BENCH("cms_add", NUM_KEYS,
          for (i = 0; i < NUM_KEYS; ++i) bench_sink += (unsigned long long)cms_add(&cms, keys[i]));
    BENCH("cms_check (present)", NUM_KEYS,
          for (i = 0; i < NUM_KEYS; ++i) bench_sink += (unsigned long long)cms_check(&cms, keys[i]));
    BENCH("cms_check (missing)", NUM_KEYS,
          for (i = 0; i < NUM_KEYS; ++i) bench_sink += (unsigned long long)cms_check(&cms, missing[i]));
    BENCH("cms_check (~72-char keys)", NUM_KEYS / 4,
          for (i = 0; i < NUM_KEYS / 4; ++i) bench_sink += (unsigned long long)cms_check(&cms, long_keys[i]));
    BENCH("cms_check_mean", NUM_KEYS,
          for (i = 0; i < NUM_KEYS; ++i) bench_sink += (unsigned long long)cms_check_mean(&cms, keys[i]));
    BENCH("cms_check_mean_min", NUM_KEYS,
          for (i = 0; i < NUM_KEYS; ++i) bench_sink += (unsigned long long)cms_check_mean_min(&cms, keys[i]));

    /* hashes computed once, reused for the _alt calls */
    uint64_t* h = NULL;
    BENCH("cms_get_hashes", NUM_KEYS,
          for (i = 0; i < NUM_KEYS; ++i) { h = cms_get_hashes(&cms, keys[i]); bench_sink += h[0]; free(h); });
    h = cms_get_hashes(&cms, keys[0]);
    BENCH("cms_check_alt (same hashes)", NUM_KEYS,
          for (i = 0; i < NUM_KEYS; ++i) bench_sink += (unsigned long long)cms_check_alt(&cms, h, cms.depth));
    free(h);

    CountMinSketch merged;
    BENCH("cms_merge (2 sketches)", (size_t)cms.width * cms.depth,
          bench_sink += (unsigned long long)cms_merge(&merged, 2, &cms, &cms));
    cms_destroy(&merged);

    BENCH("cms_export (file)", (size_t)cms.width * cms.depth, bench_sink += (unsigned long long)cms_export(&cms, EXPORT_PATH));
    CountMinSketch imported;
    BENCH("cms_import (file)", (size_t)cms.width * cms.depth, bench_sink += (unsigned long long)cms_import(&imported, EXPORT_PATH));
    cms_destroy(&imported);
    remove(EXPORT_PATH);

    BENCH("cms_remove", NUM_KEYS,
          for (i = 0; i < NUM_KEYS; ++i) bench_sink += (unsigned long long)cms_remove(&cms, keys[i]));
    BENCH("cms_clear", (size_t)cms.width * cms.depth, bench_sink += (unsigned long long)cms_clear(&cms));
    cms_destroy(&cms);

    /* confidence 0.99999: depth 17 */
    CountMinSketch deep;
    cms_init_optimal(&deep, 0.001f, 0.99999f);
    BENCH("cms_add (depth 17)", NUM_KEYS,
          for (i = 0; i < NUM_KEYS; ++i) bench_sink += (unsigned long long)cms_add(&deep, keys[i]));
    cms_destroy(&deep);

    printf("  checksum %llu\n", (unsigned long long)bench_sink);
    free_keys(keys, NUM_KEYS);
    free_keys(missing, NUM_KEYS);
    free_keys(long_keys, NUM_KEYS / 4);
    return 0;
}
