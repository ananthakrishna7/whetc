#include "utest_int.h"
#include "conf.h"

UTEST(conf, parses_string_int_bool)
{
    char err[128];
    Conf *t = conf_parse("name = \"whetc\"\ncount = 42\nflag = true\n"
                         "[ui]\ntheme = \"neon\"\nanim = false\n", err, sizeof err);
    ASSERT_TRUE(t != NULL);
    EXPECT_STREQ(conf_str(t, "", "name"), "whetc");
    EXPECT_EQ_INT(conf_int(t, "", "count", -1), 42);
    EXPECT_EQ_INT(conf_bool(t, "", "flag", 0), 1);
    EXPECT_STREQ(conf_str(t, "ui", "theme"), "neon");
    EXPECT_EQ_INT(conf_bool(t, "ui", "anim", 1), 0);
    EXPECT_TRUE(conf_str(t, "", "missing") == NULL);
    EXPECT_TRUE(conf_str(t, "nope", "x") == NULL);
    EXPECT_EQ_INT(conf_int(t, "", "missing", 7), 7);
    EXPECT_EQ_INT(conf_bool(t, "", "missing", 1), 1);
    EXPECT_TRUE(conf_str(t, "", "count") == NULL);        /* wrong type */
    EXPECT_EQ_INT(conf_int(t, "", "name", 9), 9);          /* wrong type */
    conf_free(t);
}

UTEST(conf, flattens_nested_tables_to_dotted_names)
{
    char err[128];
    const char *out[8];
    Conf *t = conf_parse("[lang.python]\ncmd = \"python3\"\n"
                         "[lang.c]\ncmd = \"cc\"\n[other]\nx = 1\n", err, sizeof err);
    ASSERT_TRUE(t != NULL);
    size_t n = conf_tables(t, "lang.", out, 8);
    EXPECT_EQ_INT(n, 2);
    int c = 0, py = 0;
    for (size_t i = 0; i < n; i++) {
        if (strcmp(out[i], "lang.c") == 0) c = 1;
        if (strcmp(out[i], "lang.python") == 0) py = 1;
    }
    EXPECT_TRUE(c && py);
    EXPECT_STREQ(conf_str(t, "lang.python", "cmd"), "python3");
    EXPECT_STREQ(conf_str(t, "lang.c", "cmd"), "cc");
    EXPECT_EQ_INT(conf_tables(t, "lang.", out, 1), 1);     /* max respected */
    conf_free(t);
}

UTEST(conf, parses_string_array)
{
    char err[128];
    const char *out[4];
    Conf *t = conf_parse("tags = [\"a\", \"b\", \"c\"]\nmixed = [1, 2]\n", err, sizeof err);
    ASSERT_TRUE(t != NULL);
    EXPECT_EQ_INT(conf_str_array(t, "", "tags", out, 4), 3);
    EXPECT_STREQ(out[0], "a");
    EXPECT_STREQ(out[2], "c");
    EXPECT_EQ_INT(conf_str_array(t, "", "tags", out, 2), 2);
    EXPECT_EQ_INT(conf_str_array(t, "", "absent", out, 4), 0);
    EXPECT_EQ_INT(conf_str_array(t, "", "mixed", out, 4), 0);
    conf_free(t);
}

UTEST(conf, rejects_unterminated_string)
{
    char err[128] = "";
    Conf *t = conf_parse("a = 1\nb = \"oops", err, sizeof err);
    EXPECT_TRUE(t == NULL);
    EXPECT_TRUE(strstr(err, "line 2") != NULL);
    /* tomlc17 reports a string broken by a newline on the line after it. */
    t = conf_parse("a = 1\nb = \"oops\nc = 2\n", err, sizeof err);
    EXPECT_TRUE(t == NULL);
    EXPECT_TRUE(strstr(err, "line ") != NULL);
}

UTEST(conf, ignores_comments_and_blank_lines)
{
    char err[128];
    Conf *t = conf_parse("# top\n\n  # indented\na = 1 # trailing\n\n", err, sizeof err);
    ASSERT_TRUE(t != NULL);
    EXPECT_EQ_INT(conf_int(t, "", "a", 0), 1);
    conf_free(t);
}

UTEST(conf, empty_input_is_valid)
{
    char err[128];
    Conf *t = conf_parse("", err, sizeof err);
    ASSERT_TRUE(t != NULL);
    EXPECT_TRUE(conf_str(t, "", "a") == NULL);
    EXPECT_EQ_INT(conf_tables(t, "", NULL, 0), 0);
    conf_free(t);
}

UTEST(conf, rejects_duplicate_keys)
{
    char err[128] = "";
    Conf *t = conf_parse("a = 1\na = 2\n", err, sizeof err);
    EXPECT_TRUE(t == NULL);
    EXPECT_TRUE(err[0] != '\0');
    EXPECT_TRUE(strstr(err, "line 2") != NULL);
}

UTEST(conf, status_lookups_tell_absent_from_wrong_type)
{
    char err[128];
    const char *arr[4], *sv = NULL;
    size_t cnt = 99;
    long iv = 0;
    int bv = -1;
    Conf *t = conf_parse("s = \"x\"\ni = 5\nb = true\nlist = [\"a\", \"b\"]\n"
                         "mixed = [\"a\", 1]\n[tab]\nk = 1\n", err, sizeof err);
    ASSERT_TRUE(t != NULL);

    EXPECT_EQ_INT(conf_get_str(t, "", "s", &sv), CONF_OK);
    EXPECT_STREQ(sv, "x");
    EXPECT_EQ_INT(conf_get_str(t, "", "nope", &sv), CONF_ABSENT);
    EXPECT_EQ_INT(conf_get_str(t, "nope", "s", &sv), CONF_ABSENT);
    EXPECT_EQ_INT(conf_get_str(t, "", "i", &sv), CONF_WRONG_TYPE);
    EXPECT_EQ_INT(conf_get_str(t, "", "tab", &sv), CONF_WRONG_TYPE);

    EXPECT_EQ_INT(conf_get_int(t, "", "i", &iv), CONF_OK);
    EXPECT_EQ_INT(iv, 5);
    EXPECT_EQ_INT(conf_get_int(t, "tab", "k", &iv), CONF_OK);
    EXPECT_EQ_INT(conf_get_int(t, "", "nope", &iv), CONF_ABSENT);
    EXPECT_EQ_INT(conf_get_int(t, "", "s", &iv), CONF_WRONG_TYPE);

    EXPECT_EQ_INT(conf_get_bool(t, "", "b", &bv), CONF_OK);
    EXPECT_EQ_INT(bv, 1);
    EXPECT_EQ_INT(conf_get_bool(t, "", "nope", &bv), CONF_ABSENT);
    EXPECT_EQ_INT(conf_get_bool(t, "", "i", &bv), CONF_WRONG_TYPE);

    EXPECT_EQ_INT(conf_get_str_array(t, "", "list", arr, 4, &cnt), CONF_OK);
    EXPECT_EQ_INT(cnt, 2);
    EXPECT_STREQ(arr[1], "b");
    EXPECT_EQ_INT(conf_get_str_array(t, "", "list", arr, 1, &cnt), CONF_OK);
    EXPECT_EQ_INT(cnt, 1);
    cnt = 99;
    EXPECT_EQ_INT(conf_get_str_array(t, "", "nope", arr, 4, &cnt), CONF_ABSENT);
    EXPECT_EQ_INT(cnt, 99);
    EXPECT_EQ_INT(conf_get_str_array(t, "", "s", arr, 4, &cnt), CONF_WRONG_TYPE);
    EXPECT_EQ_INT(conf_get_str_array(t, "", "mixed", arr, 4, &cnt), CONF_WRONG_TYPE);
    EXPECT_EQ_INT(conf_get_str_array(t, "", "mixed", arr, 1, &cnt), CONF_WRONG_TYPE);
    conf_free(t);
}

UTEST_MAIN();
