// cli_fuzz — picom's command line: get_early_config() then parse_config() + get_cfg(), the
// sequence picom's main()/session_init() runs on argv before connecting to X. Covers the getopt
// table and every option handler (numbers, enums, rule/condition lists through c2, --blur-kern,
// shader rules, ...).
//
// Input: the arguments, separated by NUL bytes (argv[0] is "picom"). The config file is an empty
// file the harness creates once, so parse_config() reads no user config; --config <path> in the
// input is honoured, as picom does.
// State: glibc getopt keeps a pointer into the previous argv between calls; it is reset at the
// start of every input (optind = 0 reinitialises it), as is the log level.
#include <getopt.h>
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

#define MAX_ARGS 64

static char empty_conf[4096];

static void reset_getopt(void) {
	static char arg0[] = "picom";
	static char *dummy[] = {arg0, NULL};
	optind = 0;
	opterr = 0;
	while (getopt(1, dummy, "") != -1) {
	}
	opterr = 1;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	log_set_level_tls(LOG_LEVEL_FATAL);
	reset_getopt();
	if (!empty_conf[0]) {
		const char *tmp = getenv("TMPDIR");
		snprintf(empty_conf, sizeof(empty_conf), "%s/picom-fuzz-empty-XXXXXX.conf",
		         tmp && *tmp ? tmp : "/tmp");
		int fd = mkstemps(empty_conf, 5);
		if (fd < 0) {
			empty_conf[0] = '\0';
			return 0;
		}
		close(fd);
	}

	char *buf = malloc(size + 1);
	if (!buf) {
		return 0;
	}
	memcpy(buf, data, size);
	buf[size] = '\0';

	static char arg0[] = "picom";
	char *argv[MAX_ARGS + 2];
	int argc = 0;
	argv[argc++] = arg0;
	size_t start = 0;
	for (size_t i = 0; i <= size && argc < MAX_ARGS + 1; i++) {
		if (buf[i] == '\0') {
			if (i > start || i < size) {
				argv[argc++] = buf + start;
			}
			start = i + 1;
		}
	}
	argv[argc] = NULL;

	char *config_file = NULL;
	bool all_xerrors = false, need_fork = false;
	int exit_code = 0;
	if (!get_early_config(argc, argv, &config_file, &all_xerrors, &need_fork, &exit_code)) {
		options_t opt;
		if (parse_config(&opt, config_file ? config_file : empty_conf)) {
			(void)get_cfg(&opt, argc, argv);
		}
		options_destroy(&opt);
	}
	free(config_file);
	reset_getopt();
	free(buf);
	return 0;
}
