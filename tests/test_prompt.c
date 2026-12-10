#include "test.h"
#include "../src/security/prompt.h"

static prompt_answer_t answer_for(const char *input) {
    feed_stdin(input);
    return get_prompt_answer();
}

static void test_answers(void) {
    capture_t capture;
    capture_start(&capture, STDERR_FILENO);

    CHECK(answer_for("y\n") == PROMPT_YES, "y");
    CHECK(answer_for("YES\n") == PROMPT_YES, "YES");
    CHECK(answer_for("  yes  \n") == PROMPT_YES, "spaces around yes");
    CHECK(answer_for("n\n") == PROMPT_NO, "n");
    CHECK(answer_for("No\n") == PROMPT_NO, "No");
    CHECK(answer_for("\n") == PROMPT_NO, "empty line means no");
    CHECK(answer_for("") == PROMPT_NO, "EOF (Ctrl-D) means no");
    CHECK(answer_for("y") == PROMPT_YES, "last line without newline");
    CHECK(answer_for("maybe\n") == PROMPT_INVALID, "anything else is invalid");
    CHECK(answer_for("yy\n") == PROMPT_INVALID, "yy");

    feed_stdin("yyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyy\ny\n");
    CHECK(get_prompt_answer() == PROMPT_INVALID, "a too long line is invalid");
    CHECK(get_prompt_answer() == PROMPT_YES, "the rest of a too long line is skipped");

    free(capture_end(&capture));
}

static bool confirm(const char *input, char **prompt_text) {
    feed_stdin(input);
    capture_t capture;
    capture_start(&capture, STDERR_FILENO);
    const bool yes = prompt_confirm("erase %s?", "/dev/sdx");
    *prompt_text = capture_end(&capture);
    return yes;
}

static void test_confirm(void) {
    char *out = NULL;

    CHECK(confirm("y\n", &out), "yes");
    CHECK(strstr(out, "erase /dev/sdx?") && strstr(out, "[y/N]"), "prompt text: '%s'", out);
    free(out);

    CHECK(!confirm("n\n", &out), "no");
    free(out);

    CHECK(!confirm("", &out), "EOF is no");
    free(out);

    CHECK(confirm("maybe\ny\n", &out), "asks again after an invalid answer");
    CHECK(strstr(out, "type y or n") && count_of(out, "[y/N]") == 2, "second prompt: '%s'", out);
    free(out);

    CHECK(!confirm("a\nb\nc\ny\n", &out), "gives up after three invalid answers");
    CHECK(count_of(out, "[y/N]") == PROMPT_MAX_TRIES, "asked %d times", PROMPT_MAX_TRIES);
    free(out);
}

int main(void) {
    test_init();
    test_answers();
    test_confirm();
    return test_done("prompt");
}
