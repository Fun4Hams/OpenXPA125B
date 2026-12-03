#ifndef CAT_H
#define CAT_H

#include <stddef.h>

/* Feed received bytes; complete commands are executed and answered. */
void cat_feed(char c);
void cat_poll(void);

/* Exposed for host-side unit tests: execute one command (without the ';')
 * and write the reply (including ';') into out. Returns reply length. */
size_t cat_execute(const char *cmd, size_t len, char *out, size_t out_size);

#endif
