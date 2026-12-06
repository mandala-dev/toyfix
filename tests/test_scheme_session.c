#include "scheme_session.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check(int condition, const char *description, const pscm_toyfix_error_t *error) {
    if (condition) return;
    fprintf(stderr, "%s: %s\n", description, error->message);
    exit(1);
}

int main(void) {
    pscm_toyfix_error_t error = {{0}};
    pscm_toyfix_t *host = pscm_toyfix_create();
    check(host != NULL, "create host", &error);
    const char *source =
        "(define table (make-hash-table (make-comparator string? string=? #f string-hash)))\n"
        "(let ((state 0))"
        "  (toyfix-on! 'key-down (lambda (key) (hash-table-set! table key (list 42 #f))))"
        "  (toyfix-on! 'update (lambda (dt)"
        "    (set! state (+ state 1))"
        "    (cons (+ dt state) (hash-table-ref/default table \"Space\" '())))))\n"
        "(toyfix-on! 'fault (lambda (key) (/ 1 0)))\n"
        "(define (loop) (loop))\n"
        "(toyfix-on! 'loop (lambda (key) (loop)))";
    check(pscm_toyfix_reload(host, source, &error), "load script", &error);
    scm_val value;
    check(pscm_toyfix_event(host, "key-down", "Space", NULL, &error), "dispatch key", &error);
    check(pscm_toyfix_update(host, 0.5, &value, &error), "first update", &error);
    check(scm_is_pair(value), "first update returns a list", &error);
    scm_flonum_t *number = scm_to_ptr(scm_car(value));
    check(number->value == 1.5 && scm_to_fixnum(scm_car(scm_cdr(value))) == 42,
          "callback state and hash table payload", &error);
    check(!pscm_toyfix_reload(host, "(define x", &error) && error.message[0],
          "failed parse reports a diagnostic", &error);
    check(!pscm_toyfix_reload(host, "(missing-function)", &error) && strstr(error.message, "unbound"),
          "failed initialization reports a diagnostic", &error);
    check(!pscm_toyfix_event(host, "fault", "", NULL, &error) && strstr(error.message, "zero"),
          "callback runtime error is contained", &error);
    check(!pscm_toyfix_event(host, "loop", "", NULL, &error) && strstr(error.message, "limit"),
          "runaway callback is contained", &error);
    check(pscm_toyfix_update(host, 0.5, &value, &error), "old script survives errors", &error);
    number = scm_to_ptr(scm_car(value));
    check(number->value == 2.5, "old script retains captured state", &error);
    check(pscm_toyfix_reload(host, "(toyfix-on! 'update (lambda (dt) 17))", &error),
          "replace script", &error);
    check(pscm_toyfix_update(host, 0.5, &value, &error) && scm_to_fixnum(value) == 17,
          "new script replaces callbacks", &error);
    check(pscm_toyfix_event(host, "fault", "", &value, &error) && value == SCM_VOID,
          "old callback removed", &error);
    pscm_toyfix_destroy(host);
    return 0;
}
