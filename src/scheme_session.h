#ifndef PSCM_TOYFIX_SESSION_H
#define PSCM_TOYFIX_SESSION_H

#include "embed/eval.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct pscm_toyfix pscm_toyfix_t;

typedef pscm_error pscm_toyfix_error_t;

// Call on one host thread. Results are borrowed until successful reload or destroy.
pscm_toyfix_t *pscm_toyfix_create(void);
void pscm_toyfix_destroy(pscm_toyfix_t *host);
int pscm_toyfix_reload(pscm_toyfix_t *host, const char *source, pscm_toyfix_error_t *error);
int pscm_toyfix_event(pscm_toyfix_t *host, const char *name, const char *payload,
                      scm_val *result, pscm_toyfix_error_t *error);
int pscm_toyfix_update(pscm_toyfix_t *host, double seconds, scm_val *result,
                       pscm_toyfix_error_t *error);

#ifdef __cplusplus
}
#endif

#endif
