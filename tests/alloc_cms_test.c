/* C99 plus POSIX (clock_gettime in minunit); must come before any include */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "minunit.h"
#include "../src/count_min_sketch.h"
#include "alloc_fail.h"

/* Allocation-failure tests for the count-min sketch; built and run by `make test-alloc` */

#define NUM_KEYS 24
#define WIDTH 100
#define DEPTH 5
#define EXPORT_PATH "./dist/alloc_test_cms.cms"

static void key_name(int i, char* buf, size_t size) {
    snprintf(buf, size, "key-%d", i);
}

/* a lookup that fails returns CMS_ERROR, which is only allowed when an allocation was made to fail */
static int __lookup_failed(int32_t r, long injected_before) {
    return r == CMS_ERROR && cu_alloc_injected() == injected_before;
}

/* cms_init returns CMS_ERROR, or a usable sketch */
static int op_init(void* p) {
    (void)p;
    CountMinSketch t;
    if (cms_init(&t, WIDTH, DEPTH) != CMS_SUCCESS)
        return 0;
    int bad = t.bins == NULL;
    if (!bad && cms_add(&t, "x") != CMS_ERROR) {
        long before = cu_alloc_injected();
        int32_t r = cms_check(&t, "x");
        bad |= __lookup_failed(r, before) || (r != CMS_ERROR && r < 1);
    }
    cms_destroy(&t);
    return bad;
}

typedef struct {
    CountMinSketch cms;
    CountMinSketch other;
    int ok;
} cms_ctx;

static void setup_empty(void* p) {
    cms_ctx* c = (cms_ctx*)p;
    c->ok = cms_init(&c->cms, WIDTH, DEPTH) == CMS_SUCCESS;
}

/* deeper than the hashes kept on the stack, so add / check / remove allocate them */
static void setup_deep(void* p) {
    cms_ctx* c = (cms_ctx*)p;
    c->ok = cms_init(&c->cms, WIDTH, 40) == CMS_SUCCESS;
}

static void teardown(void* p) {
    cms_ctx* c = (cms_ctx*)p;
    if (c->ok)
        cms_destroy(&c->cms);
}

/*  each add / remove succeeds, or fails with CMS_ERROR and leaves the sketch as it was; every key still
    added is counted at least once, and the lookups only fail when an allocation failed */
static int op_add_check_remove(void* p) {
    cms_ctx* c = (cms_ctx*)p;
    if (!c->ok)
        return 0;
    char added[NUM_KEYS] = {0};
    int64_t count = 0;
    int i, bad = 0;
    char key[32];
    size_t bins_size = (size_t)c->cms.width * c->cms.depth * sizeof(int32_t);
    int32_t* before_bins = (int32_t*)malloc(bins_size);  /* the test's own allocations are never made to fail */
    for (i = 0; i < NUM_KEYS; ++i) {
        key_name(i, key, sizeof(key));
        memcpy(before_bins, c->cms.bins, bins_size);
        if (cms_add(&c->cms, key) != CMS_ERROR) {
            added[i] = 1;
            ++count;
        } else {
            bad |= memcmp(before_bins, c->cms.bins, bins_size) != 0;  /* nothing was added */
        }
        bad |= c->cms.elements_added != count;
    }
    for (i = 0; i < NUM_KEYS; i += 2) {  /* remove every other key */
        key_name(i, key, sizeof(key));
        if (added[i] && cms_remove(&c->cms, key) != CMS_ERROR) {
            added[i] = 0;
            --count;
        }
        bad |= c->cms.elements_added != count;
    }
    free(before_bins);
    for (i = 0; i < NUM_KEYS; ++i) {
        key_name(i, key, sizeof(key));
        if (!added[i])
            continue;
        long before = cu_alloc_injected();
        int32_t r = cms_check(&c->cms, key);
        bad |= __lookup_failed(r, before) || (r != CMS_ERROR && r < 1);  /* it was added at least once */
        before = cu_alloc_injected();
        bad |= __lookup_failed(cms_check_mean(&c->cms, key), before);
        before = cu_alloc_injected();
        bad |= __lookup_failed(cms_check_mean_min(&c->cms, key), before);
    }
    return bad;
}


/* merging returns CMS_ERROR, or a sketch whose bins and count are the sum of the inputs */
static void setup_two(void* p) {
    cms_ctx* c = (cms_ctx*)p;
    c->ok = 0;
    if (cms_init(&c->cms, WIDTH, DEPTH) != CMS_SUCCESS)
        return;
    if (cms_init(&c->other, WIDTH, DEPTH) != CMS_SUCCESS) {
        cms_destroy(&c->cms);
        return;
    }
    char key[32];
    for (int i = 0; i < 5; ++i) {
        key_name(i, key, sizeof(key));
        cms_add(&c->cms, key);
        key_name(i + 3, key, sizeof(key));
        cms_add(&c->other, key);
    }
    c->ok = 1;
}

static void teardown_two(void* p) {
    cms_ctx* c = (cms_ctx*)p;
    if (c->ok) {
        cms_destroy(&c->cms);
        cms_destroy(&c->other);
    }
}

static int op_merge(void* p) {
    cms_ctx* c = (cms_ctx*)p;
    if (!c->ok)
        return 0;
    CountMinSketch m;
    if (cms_merge(&m, 2, &c->cms, &c->other) != CMS_SUCCESS)
        return 0;
    int bad = m.bins == NULL || m.elements_added != c->cms.elements_added + c->other.elements_added;
    for (uint32_t i = 0; !bad && i < m.width * m.depth; ++i)
        bad |= m.bins[i] != c->cms.bins[i] + c->other.bins[i];
    cms_destroy(&m);
    return bad;
}


/* importing a file returns CMS_ERROR, or the same sketch */
static void setup_file(void* p) {
    cms_ctx* c = (cms_ctx*)p;
    setup_empty(p);
    if (!c->ok)
        return;
    char key[32];
    for (int i = 0; i < 5; ++i) {
        key_name(i, key, sizeof(key));
        cms_add(&c->cms, key);
    }
    c->ok = cms_export(&c->cms, EXPORT_PATH) == CMS_SUCCESS;
    if (!c->ok)
        cms_destroy(&c->cms);
}

static int op_file_import(void* p) {
    cms_ctx* c = (cms_ctx*)p;
    if (!c->ok)
        return 0;
    CountMinSketch t;
    if (cms_import(&t, EXPORT_PATH) != CMS_SUCCESS)
        return 0;
    int bad = t.bins == NULL || t.width != c->cms.width || t.depth != c->cms.depth ||
              t.elements_added != c->cms.elements_added ||
              memcmp(t.bins, c->cms.bins, (size_t)c->cms.width * c->cms.depth * sizeof(int32_t)) != 0;
    cms_destroy(&t);
    return bad;
}


MU_TEST(test_init) {
    mu_assert_alloc_sweep(NULL, op_init, NULL, NULL);
}

MU_TEST(test_add_check_remove) {
    cms_ctx c;
    mu_assert_alloc_sweep(setup_deep, op_add_check_remove, teardown, &c);
}

MU_TEST(test_merge) {
    cms_ctx c;
    mu_assert_alloc_sweep(setup_two, op_merge, teardown_two, &c);
}

MU_TEST(test_file_import) {
    cms_ctx c;
    mu_assert_alloc_sweep(setup_file, op_file_import, teardown, &c);
    remove(EXPORT_PATH);
}


MU_TEST_SUITE(test_suite) {
    MU_RUN_TEST(test_init);
    MU_RUN_TEST(test_add_check_remove);
    MU_RUN_TEST(test_merge);
    MU_RUN_TEST(test_file_import);
}

int main(void) {
    printf("\nRunning count-min sketch allocation-failure tests...\n");
    MU_RUN_SUITE(test_suite);
    MU_REPORT();
    printf("Number failed tests: %d\n", minunit_fail);
    return minunit_fail;
}
