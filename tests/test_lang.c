#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "utest_int.h"
#include "conf.h"
#include "lang.h"

static Conf *parse(const char *s)
{
    char err[128];
    return conf_parse(s, err, sizeof err);
}

static Conf *load_real(void)
{
    FILE *f = fopen("languages.toml", "rb");
    static char buf[8192];
    size_t n;
    if (!f) return NULL;
    n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = '\0';
    return parse(buf);
}

UTEST(lang, loads_c_and_python)
{
    Lang l;
    char err[128];
    Conf *t = load_real();
    ASSERT_TRUE(t != NULL);
    ASSERT_EQ_INT(lang_load(t, "c", &l, err, sizeof err), 0);
    EXPECT_STREQ(l.name, "c");
    EXPECT_STREQ(l.ext, "c");
    EXPECT_STREQ(l.compile, "cc -O2 -o {out} {src} -lm");
    EXPECT_STREQ(l.run, "{out}");
    EXPECT_STREQ(l.debug_compile,
                 "cc -g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer -o {out} {src} -lm");
    EXPECT_STREQ(l.debug_run, "{out}");
    ASSERT_EQ_INT(lang_load(t, "python", &l, err, sizeof err), 0);
    EXPECT_STREQ(l.ext, "py");
    EXPECT_STREQ(l.run, "python3 {src}");
    EXPECT_STREQ(l.debug_run, "python3 -X dev -X faulthandler {src}");
    conf_free(t);
}

UTEST(lang, python_has_empty_compile)
{
    Lang l;
    char err[128];
    Conf *t = load_real();
    ASSERT_TRUE(t != NULL);
    ASSERT_EQ_INT(lang_load(t, "python", &l, err, sizeof err), 0);
    EXPECT_STREQ(l.compile, "");
    EXPECT_STREQ(l.debug_compile, "");
    conf_free(t);
}

UTEST(lang, debug_run_defaults_to_run)
{
    Lang l;
    char err[128];
    Conf *t = parse("[lang.x]\next = \"x\"\nrun = \"./x {src}\"\n");
    ASSERT_TRUE(t != NULL);
    ASSERT_EQ_INT(lang_load(t, "x", &l, err, sizeof err), 0);
    EXPECT_STREQ(l.debug_run, "./x {src}");
    conf_free(t);
}

UTEST(lang, unknown_language_fails)
{
    Lang l;
    char err[128];
    Conf *t = load_real();
    ASSERT_TRUE(t != NULL);
    EXPECT_EQ_INT(lang_load(t, "cobol", &l, err, sizeof err), -1);
    EXPECT_STREQ(err, "unknown language 'cobol'");
    conf_free(t);
}

UTEST(lang, bad_name_fails)
{
    Lang l;
    char err[128];
    Conf *t = load_real();
    ASSERT_TRUE(t != NULL);
    EXPECT_EQ_INT(lang_load(t, "C", &l, err, sizeof err), -1);
    EXPECT_EQ_INT(lang_load(t, "", &l, err, sizeof err), -1);
    EXPECT_EQ_INT(lang_load(t, "a.b", &l, err, sizeof err), -1);
    EXPECT_EQ_INT(lang_load(t, "abcdefghijklmnopqrstuvwx", &l, err, sizeof err), -1);
    conf_free(t);
}

UTEST(lang, missing_run_fails)
{
    Lang l;
    char err[128];
    Conf *t = parse("[lang.x]\next = \"x\"\n");
    ASSERT_TRUE(t != NULL);
    EXPECT_EQ_INT(lang_load(t, "x", &l, err, sizeof err), -1);
    EXPECT_TRUE(strstr(err, "run") != NULL);
    conf_free(t);
}

UTEST(lang, missing_ext_fails)
{
    Lang l;
    char err[128];
    Conf *t = parse("[lang.x]\nrun = \"x\"\n");
    ASSERT_TRUE(t != NULL);
    EXPECT_EQ_INT(lang_load(t, "x", &l, err, sizeof err), -1);
    EXPECT_TRUE(strstr(err, "ext") != NULL);
    conf_free(t);
}

UTEST(lang, wrong_type_fails)
{
    Lang l;
    char err[128];
    Conf *t = parse("[lang.x]\next = \"x\"\nrun = 5\n");
    Conf *u = parse("[lang.x]\next = \"x\"\nrun = \"r\"\ncompile = true\n");
    ASSERT_TRUE(t != NULL && u != NULL);
    EXPECT_EQ_INT(lang_load(t, "x", &l, err, sizeof err), -1);
    EXPECT_TRUE(strstr(err, "run") != NULL);
    EXPECT_EQ_INT(lang_load(u, "x", &l, err, sizeof err), -1);
    EXPECT_TRUE(strstr(err, "compile") != NULL);
    conf_free(t);
    conf_free(u);
}

UTEST(lang, bad_ext_fails)
{
    Lang l;
    char err[128];
    const char *bad[] = { ".c", "C", "", "abcdefgh", "c y" };
    size_t i;
    for (i = 0; i < sizeof bad / sizeof *bad; i++) {
        char doc[128];
        Conf *t;
        snprintf(doc, sizeof doc, "[lang.x]\next = \"%s\"\nrun = \"r\"\n", bad[i]);
        t = parse(doc);
        ASSERT_TRUE(t != NULL);
        EXPECT_EQ_INT(lang_load(t, "x", &l, err, sizeof err), -1);
        EXPECT_TRUE(strstr(err, "ext") != NULL);
        conf_free(t);
    }
    {
        Conf *t = parse("[lang.x]\next = \"c++\"\nrun = \"r\"\n");
        ASSERT_TRUE(t != NULL);
        EXPECT_EQ_INT(lang_load(t, "x", &l, err, sizeof err), 0);
        conf_free(t);
    }
}

UTEST(lang, too_long_command_fails)
{
    Lang l;
    char err[128];
    char doc[600];
    char cmd[300];
    Conf *t;
    memset(cmd, 'a', 256);
    cmd[256] = '\0';
    snprintf(doc, sizeof doc, "[lang.x]\next = \"x\"\nrun = \"%s\"\n", cmd);
    t = parse(doc);
    ASSERT_TRUE(t != NULL);
    EXPECT_EQ_INT(lang_load(t, "x", &l, err, sizeof err), -1);
    EXPECT_TRUE(strstr(err, "run") != NULL);
    EXPECT_TRUE(strstr(err, "long") != NULL);
    conf_free(t);
    /* 255 characters is accepted */
    cmd[255] = '\0';
    snprintf(doc, sizeof doc, "[lang.x]\next = \"x\"\nrun = \"%s\"\n", cmd);
    t = parse(doc);
    ASSERT_TRUE(t != NULL);
    EXPECT_EQ_INT(lang_load(t, "x", &l, err, sizeof err), 0);
    EXPECT_EQ_INT(strlen(l.run), 255);
    conf_free(t);
}

UTEST(lang, unknown_placeholder_in_config_fails)
{
    Lang l;
    char err[128];
    Conf *t = parse("[lang.x]\next = \"x\"\nrun = \"{bogus} {src}\"\n");
    ASSERT_TRUE(t != NULL);
    EXPECT_EQ_INT(lang_load(t, "x", &l, err, sizeof err), -1);
    EXPECT_TRUE(strstr(err, "run") != NULL);
    EXPECT_TRUE(strstr(err, "bogus") != NULL || strstr(err, "placeholder") != NULL);
    conf_free(t);
}

UTEST(lang, names_lists_and_reports_total)
{
    const char *n[1];
    const char *n2[4];
    Conf *t = load_real();
    ASSERT_TRUE(t != NULL);
    EXPECT_EQ_INT(lang_names(t, n2, 4), 2);
    EXPECT_STREQ(n2[0], "c");
    EXPECT_STREQ(n2[1], "python");
    EXPECT_EQ_INT(lang_names(t, n, 1), 2);   /* total, even though max is 1 */
    EXPECT_EQ_INT(lang_names(t, NULL, 0), 2);
    conf_free(t);
}

UTEST(lang, expand_replaces_both_placeholders)
{
    char buf[64];
    EXPECT_EQ_INT(lang_expand("cc -o {out} {src} {src}", "a.c", "a.out", buf, sizeof buf), 0);
    EXPECT_STREQ(buf, "cc -o a.out a.c a.c");
}

UTEST(lang, expand_literal_braces)
{
    char buf[64];
    EXPECT_EQ_INT(lang_expand("echo {{x}} {src}", "s", "o", buf, sizeof buf), 0);
    EXPECT_STREQ(buf, "echo {x} s");
}

UTEST(lang, expand_unknown_placeholder_fails)
{
    char buf[64];
    EXPECT_EQ_INT(lang_expand("{nope}", "s", "o", buf, sizeof buf), -1);
    EXPECT_EQ_INT(lang_expand("{src", "s", "o", buf, sizeof buf), -1);
    EXPECT_EQ_INT(lang_expand("a } b", "s", "o", buf, sizeof buf), -1);
    EXPECT_EQ_INT(lang_expand("{}", "s", "o", buf, sizeof buf), -1);
}

UTEST(lang, expand_overflow_returns_minus_one)
{
    char buf[8];
    EXPECT_EQ_INT(lang_expand("cc -o {out} {src}", "a.c", "a.out", buf, sizeof buf), -1);
    EXPECT_EQ_INT(strlen(buf) < sizeof buf, 1);   /* still NUL-terminated */
    /* exact fit: 7 chars + NUL */
    EXPECT_EQ_INT(lang_expand("{src}", "1234567", "o", buf, sizeof buf), 0);
    EXPECT_STREQ(buf, "1234567");
    EXPECT_EQ_INT(lang_expand("{src}", "12345678", "o", buf, sizeof buf), -1);
}

UTEST(lang, shell_quote_cases)
{
    char buf[64];
    EXPECT_EQ_INT(lang_shell_quote("plain", buf, sizeof buf), 0);
    EXPECT_STREQ(buf, "'plain'");
    EXPECT_EQ_INT(lang_shell_quote("a b", buf, sizeof buf), 0);
    EXPECT_STREQ(buf, "'a b'");
    EXPECT_EQ_INT(lang_shell_quote("it's", buf, sizeof buf), 0);
    EXPECT_STREQ(buf, "'it'\\''s'");
    EXPECT_EQ_INT(lang_shell_quote("$HOME`id`", buf, sizeof buf), 0);
    EXPECT_STREQ(buf, "'$HOME`id`'");
    EXPECT_EQ_INT(lang_shell_quote("", buf, sizeof buf), 0);
    EXPECT_STREQ(buf, "''");
}

UTEST(lang, shell_quote_overflow)
{
    char buf[8];
    EXPECT_EQ_INT(lang_shell_quote("abcdef", buf, sizeof buf), -1);   /* needs 9 */
    EXPECT_EQ_INT(lang_shell_quote("abcde", buf, sizeof buf), 0);     /* needs 8 incl NUL */
    EXPECT_STREQ(buf, "'abcde'");
    EXPECT_EQ_INT(lang_shell_quote("a'b", buf, 4), -1);
    EXPECT_EQ_INT(lang_shell_quote("a", buf, 0), -1);
}

UTEST_MAIN();
