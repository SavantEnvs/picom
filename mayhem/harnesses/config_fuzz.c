// config_fuzz — picom's configuration file loader: parse_config() on a file holding the input.
// That is libconfig's parser plus everything picom builds from the settings: rules / window
// conditions (c2), wintypes, opacity/corner rules, blur kernels, shader specs, animation presets
// and animation scripts (compiled). This is exactly what `picom --config <file>` does before it
// talks to X.
//
// State: the input is written to a fresh mkstemps() file under $TMPDIR and removed afterwards.
// `@include` paths resolve relative to that file's directory (libconfig), so an input may read
// another file there; nothing the harness keeps survives between inputs.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "config.h"
#include "log.h"
#include "options.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	log_set_level_tls(LOG_LEVEL_FATAL);
	const char *tmp = getenv("TMPDIR");
	if (!tmp || !*tmp) {
		tmp = "/tmp";
	}
	char path[4096];
	snprintf(path, sizeof(path), "%s/picom-fuzz-XXXXXX.conf", tmp);
	int fd = mkstemps(path, 5);
	if (fd < 0) {
		return 0;
	}
	size_t off = 0;
	while (off < size) {
		ssize_t w = write(fd, data + off, size - off);
		if (w <= 0) {
			break;
		}
		off += (size_t)w;
	}
	close(fd);

	options_t opt;
	parse_config(&opt, path);
	options_destroy(&opt);
	unlink(path);
	return 0;
}
