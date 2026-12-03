// script_fuzz — picom's animation script language: a libconfig group (as found in an
// `animations = ( { ... } )` entry of picom.conf) is compiled by script_compile() — expression
// parser, curve parser, dependency/cycle resolution, bytecode generation — and, if it compiles,
// run by the bytecode interpreter (script_instance_evaluate) over the whole timeline, which
// parse_config() alone never executes. Mirrors script_compile_str() in src/transition/script.c.
#include <libconfig.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "log.h"
#include "transition/script.h"
#include "wm/win.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	log_set_level_tls(LOG_LEVEL_FATAL);
	char *s = malloc(size + 1);
	if (!s) {
		return 0;
	}
	memcpy(s, data, size);
	s[size] = '\0';

	config_t cfg;
	config_init(&cfg);
	config_set_auto_convert(&cfg, 1);
	if (config_read_string(&cfg, s) == CONFIG_TRUE) {
		// Compile exactly as picom compiles a window animation (config_libconfig.c
		// compile_win_script): window context variables + window outputs.
		struct script_output_info outputs[ARR_SIZE(win_script_outputs)];
		memcpy(outputs, win_script_outputs, sizeof(win_script_outputs));
		char *err = NULL;
		struct script *script = script_compile(
		    config_root_setting(&cfg), (struct script_parse_config){.context_info = win_script_context_info,
		                                                    .output_info = outputs}, &err);
		free(err);
		if (script) {
			struct win_script_context ctx = {
			    .x = 10, .y = 20, .width = 640, .height = 480,
			    .x_before = 0, .y_before = 0, .width_before = 320, .height_before = 240,
			    .opacity_before = 0, .opacity = 1, .blur_opacity_before = 0, .blur_opacity = 1,
			    .monitor_x = 0, .monitor_y = 0, .monitor_width = 1920, .monitor_height = 1080,
			};
			struct script_instance *inst = script_instance_new(script);
			unsigned elapsed = script_elapsed_slot(script);
			double total = inst->memory[script_total_duration_slot(script)];
			double step = total > 0 && total < 1e6 ? total / 4 : 1;
			script_instance_evaluate(inst, &ctx, true);
			for (int i = 0; i < 6; i++) {
				inst->memory[elapsed] += step;
				script_instance_evaluate(inst, &ctx, false);
			}
			free(inst);
			script_free(script);
		}
	}
	config_destroy(&cfg);
	free(s);
	return 0;
}
