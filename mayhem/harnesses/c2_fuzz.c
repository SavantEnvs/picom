// c2_fuzz — picom's window-condition ("c2") language parser, the code every rule/blacklist
// string in the config file and on the command line goes through.
// Ported from upstream src/fuzzer/c2.c, updated to the current c2_parse() API (4 args, returns a
// struct c2_condition * the caller frees) and NUL-terminating a copy of the input instead of
// rejecting unterminated ones. Each parsed condition is also printed back with
// c2_condition_to_str() and re-parsed, which exercises the printer on every parse tree.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "c2.h"
#include "log.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	// Process-global log level: reset every input (picom's constructor installs the stderr logger).
	log_set_level_tls(LOG_LEVEL_FATAL);
	char *s = malloc(size + 1);
	if (!s) {
		return 0;
	}
	memcpy(s, data, size);
	s[size] = '\0';

	bool deprecated = false;
	c2_condition *c = c2_parse(NULL, s, NULL, &deprecated);
	if (c) {
		const char *str = c2_condition_to_str(c);
		if (str) {
			char *copy = strdup(str);
			bool dep2 = false;
			c2_condition *c2 = c2_parse(NULL, copy, NULL, &dep2);
			if (c2) {
				c2_free_condition(c2, NULL);
			}
			free(copy);
		}
		c2_free_condition(c, NULL);
	}
	free(s);
	return 0;
}
