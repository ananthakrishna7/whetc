#include "t.h"
#include "conf.h"

static void parses_string_int_bool(void)
{
    char err[128];
    Conf *t = conf_parse("name = \"whetc\"\ncount = 42\nflag = true\n"
                         "[ui]\ntheme = \"neon\"\nanim = false\n", err, sizeof err);
    T_CHECK(t != NULL);
    T_EQ_STR(conf_str(t, "", "name"), "whetc");
    T_EQ_INT(conf_int(t, "", "count", -1), 42);
    T_EQ_INT(conf_bool(t, "", "flag", 0), 1);
    T_EQ_STR(conf_str(t, "ui", "theme"), "neon");
    T_EQ_INT(conf_bool(t, "ui", "anim", 1), 0);
    T_CHECK(conf_str(t, "", "missing") == NULL);
    T_CHECK(conf_str(t, "nope", "x") == NULL);
    T_EQ_INT(conf_int(t, "", "missing", 7), 7);
    T_EQ_INT(conf_bool(t, "", "missing", 1), 1);
    T_CHECK(conf_str(t, "", "count") == NULL);        /* wrong type */
    T_EQ_INT(conf_int(t, "", "name", 9), 9);          /* wrong type */
    conf_free(t);
}

static void flattens_nested_tables_to_dotted_names(void)
{
    char err[128];
    const char *out[8];
    Conf *t = conf_parse("[lang.python]\ncmd = \"python3\"\n"
                         "[lang.c]\ncmd = \"cc\"\n[other]\nx = 1\n", err, sizeof err);
    T_CHECK(t != NULL);
    size_t n = conf_tables(t, "lang.", out, 8);
    T_EQ_INT(n, 2);
    int c = 0, py = 0;
    for (size_t i = 0; i < n; i++) {
        if (strcmp(out[i], "lang.c") == 0) c = 1;
        if (strcmp(out[i], "lang.python") == 0) py = 1;
    }
    T_CHECK(c && py);
    T_EQ_STR(conf_str(t, "lang.python", "cmd"), "python3");
    T_EQ_STR(conf_str(t, "lang.c", "cmd"), "cc");
    T_EQ_INT(conf_tables(t, "lang.", out, 1), 1);     /* max respected */
    conf_free(t);
}

static void parses_string_array(void)
{
    char err[128];
    const char *out[4];
    Conf *t = conf_parse("tags = [\"a\", \"b\", \"c\"]\nmixed = [1, 2]\n", err, sizeof err);
    T_CHECK(t != NULL);
    T_EQ_INT(conf_str_array(t, "", "tags", out, 4), 3);
    T_EQ_STR(out[0], "a");
    T_EQ_STR(out[2], "c");
    T_EQ_INT(conf_str_array(t, "", "tags", out, 2), 2);
    T_EQ_INT(conf_str_array(t, "", "absent", out, 4), 0);
    T_EQ_INT(conf_str_array(t, "", "mixed", out, 4), 0);
    conf_free(t);
}

static void rejects_unterminated_string(void)
{
    char err[128] = "";
    Conf *t = conf_parse("a = 1\nb = \"oops", err, sizeof err);
    T_CHECK(t == NULL);
    T_CHECK(strstr(err, "line 2") != NULL);
    /* tomlc17 reports a string broken by a newline on the line after it. */
    t = conf_parse("a = 1\nb = \"oops\nc = 2\n", err, sizeof err);
    T_CHECK(t == NULL);
    T_CHECK(strstr(err, "line ") != NULL);
}

static void ignores_comments_and_blank_lines(void)
{
    char err[128];
    Conf *t = conf_parse("# top\n\n  # indented\na = 1 # trailing\n\n", err, sizeof err);
    T_CHECK(t != NULL);
    T_EQ_INT(conf_int(t, "", "a", 0), 1);
    conf_free(t);
}

static void empty_input_is_valid(void)
{
    char err[128];
    Conf *t = conf_parse("", err, sizeof err);
    T_CHECK(t != NULL);
    T_CHECK(conf_str(t, "", "a") == NULL);
    T_EQ_INT(conf_tables(t, "", NULL, 0), 0);
    conf_free(t);
}

static void rejects_duplicate_keys(void)
{
    char err[128] = "";
    Conf *t = conf_parse("a = 1\na = 2\n", err, sizeof err);
    T_CHECK(t == NULL);
    T_CHECK(err[0] != '\0');
    T_CHECK(strstr(err, "line 2") != NULL);
}

int main(void)
{
    T_RUN(parses_string_int_bool);
    T_RUN(flattens_nested_tables_to_dotted_names);
    T_RUN(parses_string_array);
    T_RUN(rejects_unterminated_string);
    T_RUN(ignores_comments_and_blank_lines);
    T_RUN(empty_input_is_valid);
    T_RUN(rejects_duplicate_keys);
    return t_summary();
}
