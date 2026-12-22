#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "utest_int.h"
#include "problem.h"

#define FX "tests/fixtures/problems/"

UTEST(problem, loads_valid_problem)
{
    char err[256];
    Problem *p = problem_load(FX "ok", err, sizeof err);
    ASSERT_TRUE(p != NULL);
    EXPECT_STREQ(p->slug, "ok");
    EXPECT_STREQ(p->title, "Two Sum");
    EXPECT_STREQ(p->difficulty, "easy");
    EXPECT_EQ_INT(p->ntests, 2);
    EXPECT_EQ_INT(p->time_ms, 2000);
    EXPECT_EQ_INT(p->mem_mb, 256);
    EXPECT_EQ_INT(p->ntags, 2);
    EXPECT_STREQ(p->tags[0], "array");
    EXPECT_STREQ(p->tags[1], "hash");
    EXPECT_STREQ(p->source, "original");
    free(p);
}

UTEST(problem, rejects_missing_meta)
{
    char err[256];
    EXPECT_TRUE(problem_load("tests/fixtures/problems/nonexistent", err, sizeof err) == NULL);
    EXPECT_TRUE(strstr(err, "meta.toml") != NULL);
    EXPECT_TRUE(problem_load(FX "bad-meta", err, sizeof err) == NULL);
    EXPECT_TRUE(strstr(err, "bad-meta") != NULL);
}

UTEST(problem, loads_source_fields)
{
    char err[256];
    Problem *p = problem_load(FX "link-only", err, sizeof err);
    ASSERT_TRUE(p != NULL);
    EXPECT_STREQ(p->source, "link-only");
    EXPECT_STREQ(p->source_url, "https://example.org/p/1");
    EXPECT_STREQ(p->source_licence, "CC-BY-SA-4.0");
    EXPECT_STREQ(p->attribution, "Example Authors");
    EXPECT_STREQ(p->difficulty, "hard");
    EXPECT_EQ_INT(p->time_ms, 500);
    EXPECT_EQ_INT(p->mem_mb, 64);
    free(p);
}

UTEST(problem, rejects_unknown_difficulty)
{
    char err[256];
    EXPECT_TRUE(problem_load(FX "bad-difficulty", err, sizeof err) == NULL);
    EXPECT_TRUE(strstr(err, "difficulty") != NULL);
}

UTEST(problem, rejects_unknown_source)
{
    char err[256];
    EXPECT_TRUE(problem_load(FX "bad-source", err, sizeof err) == NULL);
    EXPECT_TRUE(strstr(err, "source") != NULL);
}

UTEST(problem, rejects_problem_with_no_tests)
{
    char err[256];
    EXPECT_TRUE(problem_load(FX "no-tests", err, sizeof err) == NULL);
    EXPECT_TRUE(strstr(err, "no-tests") != NULL);
}

UTEST(problem, unpaired_in_without_out_is_error)
{
    char err[256];
    EXPECT_TRUE(problem_load(FX "unpaired", err, sizeof err) == NULL);
    EXPECT_TRUE(strstr(err, "02.in") != NULL);
}

UTEST(problem, gap_in_numbering_is_error)
{
    char err[256];
    EXPECT_TRUE(problem_load(FX "gap", err, sizeof err) == NULL);
    EXPECT_TRUE(strstr(err, "02") != NULL);
}

UTEST(problem, rejects_too_long_title_instead_of_truncating)
{
    char err[256];
    EXPECT_TRUE(problem_load(FX "long-title", err, sizeof err) == NULL);
    EXPECT_TRUE(strstr(err, "title") != NULL);
}

UTEST(problem, rejects_more_than_eight_tags)
{
    char err[256];
    EXPECT_TRUE(problem_load(FX "many-tags", err, sizeof err) == NULL);
    EXPECT_TRUE(strstr(err, "tags") != NULL);
}

UTEST(problem, rejects_out_of_range_limits)
{
    char err[256];
    EXPECT_TRUE(problem_load(FX "bad-time", err, sizeof err) == NULL);
    EXPECT_TRUE(strstr(err, "time_ms") != NULL);
}

UTEST(problem, rejects_invalid_slug)
{
    char err[256];
    EXPECT_TRUE(problem_load(FX "Bad_Slug", err, sizeof err) == NULL);
    EXPECT_TRUE(strstr(err, "slug") != NULL);
}

UTEST(problem, rejects_dir_path_too_long)
{
    char err[256], path[700];
    memset(path, 'a', sizeof path - 1);
    path[sizeof path - 1] = 0;
    EXPECT_TRUE(problem_load(path, err, sizeof err) == NULL);
    EXPECT_TRUE(err[0] != 0);
}

UTEST(problem, error_buffer_is_always_terminated)
{
    char err[8];
    memset(err, 'z', sizeof err);
    EXPECT_TRUE(problem_load(FX "no-tests", err, sizeof err) == NULL);
    EXPECT_TRUE(memchr(err, 0, sizeof err) != NULL);
    EXPECT_TRUE(problem_load(FX "no-tests", NULL, 0) == NULL);
}

UTEST(problem, test_path_is_zero_padded)
{
    char err[256], buf[600];
    Problem *p = problem_load(FX "ok", err, sizeof err);
    ASSERT_TRUE(p != NULL);
    problem_test_path(p, 0, 0, buf, sizeof buf);
    EXPECT_STREQ(buf, FX "ok/tests/01.in");
    problem_test_path(p, 1, 1, buf, sizeof buf);
    EXPECT_STREQ(buf, FX "ok/tests/02.out");
    char tiny[6];
    problem_test_path(p, 1, 1, tiny, sizeof tiny);
    EXPECT_EQ_INT(strlen(tiny), 5);
    free(p);
}

UTEST(problem, list_sorts_easy_before_hard)
{
    size_t n = 0, skipped = 99;
    Problem **l = problems_list("tests/fixtures/problems-list", &n, &skipped);
    ASSERT_TRUE(l != NULL);
    ASSERT_EQ_INT(n, 4);
    EXPECT_STREQ(l[0]->slug, "easy-a");
    EXPECT_STREQ(l[1]->slug, "easy-b");
    EXPECT_STREQ(l[2]->slug, "medium-c");
    EXPECT_STREQ(l[3]->slug, "hard-a");
    problems_free(l, n);
}

UTEST(problem, list_skips_broken_dirs_but_loads_rest)
{
    size_t n = 0, skipped = 0;
    Problem **l = problems_list("tests/fixtures/problems-list", &n, &skipped);
    EXPECT_EQ_INT(n, 4);
    EXPECT_EQ_INT(skipped, 2);
    problems_free(l, n);
    l = problems_list("tests/fixtures/problems-list", &n, NULL);
    EXPECT_EQ_INT(n, 4);
    problems_free(l, n);
}

UTEST(problem, list_of_missing_root_is_empty)
{
    size_t n = 5, skipped = 5;
    EXPECT_TRUE(problems_list("tests/fixtures/nope", &n, &skipped) == NULL);
    EXPECT_EQ_INT(n, 0);
}

/* Returns 1 when loading the fixture fails with a message containing needle. */
static int load_error_has(const char *fixture, const char *needle)
{
    char err[256], path[128];
    snprintf(path, sizeof path, FX "%s", fixture);
    Problem *p = problem_load(path, err, sizeof err);
    int loaded = p != NULL;
    free(p);
    if (loaded || !strstr(err, needle)) {
        printf("  fixture %s: error was \"%s\", wanted \"%s\"\n", fixture, loaded ? "(loaded)" : err, needle);
        return 0;
    }
    return 1;
}

UTEST(problem, rejects_wrong_typed_values_naming_the_key)
{
    EXPECT_TRUE(load_error_has("time-str", "time_ms must be an integer"));
    EXPECT_TRUE(load_error_has("mem-str", "mem_mb must be an integer"));
    EXPECT_TRUE(load_error_has("tags-str", "tags must be an array of strings"));
    EXPECT_TRUE(load_error_has("tags-mixed", "tags must be an array of strings"));
    EXPECT_TRUE(load_error_has("source-int", "source must be a string"));
    EXPECT_TRUE(load_error_has("url-int", "source_url must be a string"));
    EXPECT_TRUE(load_error_has("title-int", "title must be a string"));
    EXPECT_TRUE(load_error_has("diff-int", "difficulty must be a string"));
}

UTEST_MAIN();
