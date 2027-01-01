#include "test.h"
#include "../src/arg_parser/arg_pars.h"

#define SEEN_MAX 8
#define SEEN_SIZE 64

static char seen[SEEN_MAX][SEEN_SIZE];
static uint32_t calls;

static bool record(const char **values, void *context) {
    if (calls < SEEN_MAX) snprintf(seen[calls], SEEN_SIZE, "%s %s %s", (const char *)context, values[0] ? values[0] : "-", values[1] ? values[1] : "-");
    ++calls;
    return true;
}

static bool fail(const char **values, void *context) {
    (void)values;
    (void)context;
    ERR(ERRC_IOError, NULL, "callback failed");
    return false;
}

static const args_t table[] = {
    {"--flag", "-f", "a flag", 0, ARG_REQ_NO_VALUE, record, "flag", DONT_EXIT_AFTER},
    {"--need", "-n", "needs a value", 1, ARG_REQ_REQUIRED_VALUE, record, "need", DONT_EXIT_AFTER},
    {"--maybe", "-m", "optional value", 1, ARG_REQ_OPTIONAL_VALUE, record, "maybe", DONT_EXIT_AFTER},
    {"--stop", "-s", "exits after", 0, ARG_REQ_NO_VALUE, record, "stop", EXIT_AFTER},
    {"--fail", "-x", "callback fails", 0, ARG_REQ_NO_VALUE, fail, NO_CONTEXT, DONT_EXIT_AFTER},
};

#define PARSE(...) parse((char *[]){"ox", __VA_ARGS__}, (int)(sizeof((char *[]){"ox", __VA_ARGS__}) / sizeof(char *)))

static uint8_t parse(char **argv, int argc) {
    calls = 0;
    memset(seen, 0, sizeof(seen));
    err_reset();
    return parse_args(argc, argv, table, ARRAY_COUNT(table));
}

static bool seen_is(uint32_t index, const char *expected) {
    return index < SEEN_MAX && strcmp(seen[index], expected) == 0;
}

static void test_values(void) {
    CHECK(parse((char *[]){"ox"}, 1) == 1 && calls == 0, "no options");

    CHECK(PARSE("-f", "--need", "v1", "-m") == 1 && calls == 3, "three options run to the end");
    CHECK(seen_is(0, "flag:-") && seen_is(1, "need:v1") && seen_is(2, "maybe:-"), "values in order: %s %s %s", seen[0], seen[1], seen[2]);

    CHECK(PARSE("--need=v2") == 1 && seen_is(0, "need:v2"), "--opt=value");
    CHECK(PARSE("-n=v3") == 1 && seen_is(0, "need:v3"), "-o=value");
    CHECK(PARSE("--maybe", "v4") == 1 && seen_is(0, "maybe:v4"), "optional value given");
    CHECK(PARSE("--maybe", "-f") == 1 && seen_is(0, "maybe:-") && seen_is(1, "flag:-"), "optional value skipped before another option");
    CHECK(PARSE("--need", "-z") == 1 && seen_is(0, "need:-z"), "an unknown token is taken as the required value");
}

static void test_errors(void) {
    CHECK(PARSE("--need") == UINT8_MAX && err_is(ERRC_InvalidInput, "Missing value for option: '--need'"), "missing value at the end");
    CHECK(PARSE("--need", "-f") == UINT8_MAX && err_is(ERRC_InvalidInput, "Missing value"), "known option is not taken as a value");
    CHECK(PARSE("--flag=1") == UINT8_MAX && err_is(ERRC_InvalidInput, "does not take a value"), "value for a flag");
    CHECK(PARSE("--need=") == UINT8_MAX && err_is(ERRC_InvalidInput, "cannot be empty"), "empty value");
    CHECK(PARSE("-q") == UINT8_MAX && err_is(ERRC_InvalidInput, "Unknown option: '-q'"), "unknown option");
    CHECK(PARSE("--fla") == UINT8_MAX && err_is(ERRC_InvalidInput, "Unknown option"), "no prefix matching");
    CHECK(PARSE("--flagx") == UINT8_MAX && err_is(ERRC_InvalidInput, "Unknown option"), "no suffix matching");
    CHECK(PARSE("-x", "-f") == UINT8_MAX && calls == 0 && err_is(ERRC_IOError, "callback failed"), "failing callback stops parsing");
}

static void test_exit_after(void) {
    CHECK(PARSE("-s", "-f") == 0 && calls == 1 && seen_is(0, "stop:-"), "options after an exit option are not run");
    CHECK(PARSE("-f", "-s", "-q") == 0 && calls == 2, "unknown options after an exit option are not checked");
}

int main(void) {
    test_init();
    test_values();
    test_errors();
    test_exit_after();
    return test_done("args");
}
