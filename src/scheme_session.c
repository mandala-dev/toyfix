#include "scheme_session.h"
#include <stdlib.h>
#include <string.h>

typedef struct handler {
    const char *event;
    pscm_handle *procedure;
    struct handler *next;
} handler_t;

struct pscm_toyfix {
    pscm_vm *vm;
    handler_t *handlers;
    int loading;
};

static scm_val subscribe(void *data, size_t argc, const scm_val *argv) {
    (void)argc;
    pscm_toyfix_t *host = data;
    if (!host->loading || !scm_is_symbol(argv[0]) || !scm_is_closure(argv[1]))
        pscm_fail("toyfix-on!: expected a symbol and procedure during initialization");
    handler_t *entry = calloc(1, sizeof(*entry));
    if (!entry) pscm_fail("out of memory");
    entry->procedure = pscm_retain(host->vm, argv[1]);
    if (!entry->procedure) { free(entry); pscm_fail("out of memory"); }
    entry->event = ((scm_symbol_t *)scm_to_ptr(argv[0]))->name;
    handler_t **tail = &host->handlers;
    while (*tail) tail = &(*tail)->next;
    *tail = entry;
    return SCM_VOID;
}

static void clear(pscm_toyfix_t *host) {
    while (host->handlers) {
        handler_t *entry = host->handlers;
        host->handlers = entry->next;
        pscm_release(entry->procedure);
        free(entry);
    }
    pscm_vm_destroy(host->vm);
}

pscm_toyfix_t *pscm_toyfix_create(void) { return calloc(1, sizeof(pscm_toyfix_t)); }

void pscm_toyfix_destroy(pscm_toyfix_t *host) {
    if (host) { clear(host); free(host); }
}

int pscm_toyfix_reload(pscm_toyfix_t *host, const char *source, pscm_error *error) {
    pscm_vm *vm = pscm_vm_create(NULL, error);
    if (!vm) return 0;
    pscm_toyfix_t old = *host;
    *host = (pscm_toyfix_t){.vm = vm, .loading = 1};
    if (!pscm_register(vm, "toyfix-on!", 2, 2, subscribe, host, error) ||
        pscm_eval(vm, "<scene>", source, NULL, error) != PSCM_OK) {
        clear(host);
        *host = old;
        return 0;
    }
    host->loading = 0;
    clear(&old);
    return 1;
}

typedef struct {
    handler_t *first;
    const char *name;
    const char *text;
    double seconds;
} event_t;

static scm_val deliver(void *data, size_t argc, const scm_val *argv) {
    (void)argc; (void)argv;
    event_t *event = data;
    scm_val arg = event->text ? scm_make_string(event->text, strlen(event->text)) :
                               scm_make_flonum(event->seconds);
    scm_val result = SCM_VOID;
    for (handler_t *entry = event->first; entry; entry = entry->next) {
        if (!strcmp(entry->event, event->name))
            result = scm_call_array(pscm_value(entry->procedure), 1, &arg);
    }
    return result;
}

static int dispatch(pscm_toyfix_t *host, event_t event, scm_val *result, pscm_error *error) {
    for (handler_t *entry = host->handlers; entry; entry = entry->next) {
        if (!strcmp(entry->event, event.name)) {
            event.first = entry;
            return pscm_with_vm(host->vm, deliver, &event, 0, NULL, result, error);
        }
    }
    if (result) *result = SCM_VOID;
    error->message[0] = 0;
    return 1;
}

int pscm_toyfix_update(pscm_toyfix_t *host, double seconds, scm_val *result, pscm_error *error) {
    return dispatch(host, (event_t){.name = "update", .seconds = seconds}, result, error);
}

int pscm_toyfix_event(pscm_toyfix_t *host, const char *name, const char *text,
                      scm_val *result, pscm_error *error) {
    return dispatch(host, (event_t){.name = name, .text = text ? text : ""}, result, error);
}
