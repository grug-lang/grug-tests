#include "tests.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__linux__)

#include <dlfcn.h>

typedef void* DllLib;
#define load_library(name) dlopen(name, RTLD_NOW | RTLD_LOCAL)
#define load_symbol(lib, name) dlsym(lib, name)

#elif defined(_WIN32) || defined(_WIN64)

#include <windows.h>

typedef HMODULE DllLib;
#define load_library(name) LoadLibrary(name)
#define load_symbol(lib, name) (void*)GetProcAddress(lib, name);

#endif

#define FATAL(...) do { \
	fprintf(stderr, "%s:%d: ", __FILE__, __LINE__); \
	fprintf(stderr, __VA_ARGS__); \
	exit(EXIT_FAILURE); \
} while (0)

static void (*p_grug_tests_run)(
	const char *,
	const char *,
	struct grug_state_vtable,
	struct grug_tests_options
);

// The fake library has no source positions, so it never passes a runtime error
// text: `error_string` stays NULL and the harness skips the
// expected_error.txt comparison with a printed notice.
static void (*p_grug_tests_runtime_error_handler)(
	const char *,
	enum grug_runtime_error_type,
	const char *,
	const char *,
	const char *
);

static game_fn p_game_fn_nothing;
static game_fn p_game_fn_magic;
static game_fn p_game_fn_d_double;
static game_fn p_game_fn_d_magic;
static game_fn p_game_fn_initialize;
static game_fn p_game_fn_initialize_bool;
static game_fn p_game_fn_identity;
static game_fn p_game_fn_default;
static generic_fn_reg p_reg_game_fn_default;
static generic_fn_reg p_reg_game_fn_specialized;
static game_fn p_game_fn_max;
static game_fn p_game_fn_say;
static game_fn p_game_fn_show;
static game_fn p_game_fn_sin;
static game_fn p_game_fn_cos;
static game_fn p_game_fn_mega;
static game_fn p_game_fn_eval_order_1;
static game_fn p_game_fn_eval_order_2;
static game_fn p_game_fn_get_false;
static game_fn p_game_fn_set_is_happy;
static game_fn p_game_fn_draw;
static game_fn p_game_fn_utils;
static game_fn p_game_fn_assert_state_is_not_null;
static game_fn p_game_fn_Utils_assert_state_is_not_null;
static game_fn p_game_fn_blocked_alrm;
static game_fn p_game_fn_spawn;
static game_fn p_game_fn_spawn_d;
static game_fn p_game_fn_has_resource;
static game_fn p_game_fn_has_optional_resource;
static game_fn p_game_fn_has_entity;
static game_fn p_game_fn_has_string;
static game_fn p_game_fn_get_opponent;
static game_fn p_game_fn_get_os;
static game_fn p_game_fn_set_d;
static game_fn p_game_fn_set_opponent;
static game_fn p_game_fn_motherload;
static game_fn p_game_fn_motherload_subless;
static game_fn p_game_fn_offset_32_bit_f32;
static game_fn p_game_fn_offset_32_bit_i32;
static game_fn p_game_fn_offset_32_bit_string;
static game_fn p_game_fn_talk;
static game_fn p_game_fn_get_position;
static game_fn p_game_fn_set_position;
static game_fn p_game_fn_cause_game_fn_error;
static game_fn p_game_fn_Utils_cause_game_fn_error;
static game_fn p_game_fn_Utils_fail;
static game_fn p_game_fn_call_on_b_fn;
static game_fn p_game_fn_call_on_b_fn_number;
static game_fn p_game_fn_Utils_call_on_b_fn;
static game_fn p_game_fn_print_csv;
static game_fn p_game_fn_box_number;
static game_fn p_game_fn_vec_new;
static game_fn p_game_fn_vec_with_capacity;
static game_fn p_game_fn_vec_push;
static game_fn p_game_fn_vec_pop;
static game_fn p_game_fn_vec_insert;

static game_fn p_game_fn_box;
static game_fn p_game_fn_box_get;

static game_fn p_game_fn_make_pair;
static game_fn p_game_fn_pair_first;
static game_fn p_game_fn_pair_second;

static const char *saved_grug_file_path;
static const char *saved_on_fn_name;
static const char *saved_mods_dir_path;

// The mode tests are the only ones whose expected calls differ between the
// two states, so the fake state remembers which one it is.
struct smoke_state {
	bool safe_mode;
};
static struct smoke_state safe_state = { true };
static struct smoke_state unsafe_state = { false };

static bool streq(const char *a, const char *b) {
	return strcmp(a, b) == 0;
}

static bool ends_with(const char* haystack, const char* needle) {
	size_t haystack_len = strlen(haystack);
	size_t needle_len = strlen(needle);
	if (needle_len > haystack_len) {
		return false;
	}
	return (strncmp(haystack + haystack_len - needle_len, needle, needle_len) == 0);
}

static bool starts_with(const char *haystack, const char *needle) {
	return strncmp(haystack, needle, strlen(needle)) == 0;
}

static bool update_called = false;
static const char *updated_resource_paths[1];
static size_t updated_resource_paths_count;
static int resource_reloading_update_count = 0;
static void update(struct grug_state* grug_state, const char** error_out) {
	(void)grug_state;

	// test_resource_reloading() never calls compile_grug_file() or
	// create_entity(), so saved_grug_file_path is never set (or is stale,
	// left over from whichever test ran before it): key off of the mods
	// dir passed to create_grug_state() instead.
	if (saved_mods_dir_path && streq(saved_mods_dir_path, ".grug_tmp_resource_reloading")) {
		switch (resource_reloading_update_count) {
			// 1st call: existing.lang was already there before
			// create_grug_state() was called, so nothing is reported.
			case 0:
				updated_resource_paths_count = 0;
				break;
			// 2nd call: new.lang just appeared while watching was already
			// live, so it's reported directly.
			case 1:
				updated_resource_paths[0] = "resource_reloading/new.lang";
				updated_resource_paths_count = 1;
				break;
			// 3rd call: existing.lang was modified, so it's reported.
			// new.lang wasn't touched again, so it isn't.
			case 2:
				updated_resource_paths[0] = "resource_reloading/existing.lang";
				updated_resource_paths_count = 1;
				break;
			// 4th call: nothing was touched since the previous call, so
			// nothing is reported.
			default:
				updated_resource_paths_count = 0;
				break;
		}
		resource_reloading_update_count++;
		*error_out = NULL;
		return;
	}

	// Same reasoning as resource_reloading above: test_code_reloading_new_file()
	// never calls compile_grug_file() or create_entity() either, since the
	// whole point is that update() alone discovers and compiles the file.
	if (saved_mods_dir_path && streq(saved_mods_dir_path, ".grug_tmp_reloading_new_file")) {
		*error_out = "Error: File is empty\n$  reloading_new_file/input-D.grug";
		return;
	}

	if (streq(saved_grug_file_path, "reloading_empty_file/input-D.grug")) {
		*error_out = "Error: File is empty\n$  reloading_empty_file/input-D.grug";
		return;
	}
	// test_code_reloading_destroyed_entity() destroyed one of its two entities,
	// so the reload runs the member scope of the live one once more and nothing
	// else.
	if (saved_mods_dir_path && streq(saved_mods_dir_path, ".grug_tmp_code_reloading_destroyed_entity")) {
		CALL_GENERIC(grug_state, identity, &(struct grug_type) {.type=GRUG_TYPE_ENUM_NUMBER}, grug_number(2.0));
		*error_out = NULL;
		return;
	}

	update_called = true;
	*error_out = NULL;
}

static const char *const *get_updated_resources(struct grug_state* grug_state, size_t *count_out) {
	(void)grug_state;
	*count_out = updated_resource_paths_count;
	return updated_resource_paths_count > 0 ? updated_resource_paths : NULL;
}

static struct grug_file_id *compile_grug_file(struct grug_state* grug_state, const char *grug_file_path, const char** error_out) {
	(void)grug_state;

	saved_grug_file_path = grug_file_path; // Read by grug_to_json() and json_to_grug()

	const char *path = (const char*)grug_file_path;

	if (starts_with(path, "err_spaces/")) {
		*error_out = "Error: Too many spaces.";
		return NULL;
	} else if (starts_with(path, "err/")) {
		// Turn "err/foo-D.grug" into "err/expected_error.txt"
		const char *last_slash = strrchr(path, '/');
		assert(last_slash);
		char expected_relative_path[4096];
		size_t dir_len = (size_t)(last_slash - path + 1);
		memcpy(expected_relative_path, path, dir_len);
		expected_relative_path[dir_len] = '\0';
		strcat(expected_relative_path, "expected_error.txt");

		char expected_path[4096] = "tests/";
		strcat(expected_path, expected_relative_path);
		FILE *f = fopen(expected_path, "r");
		assert(f);

		static char buf[4096];
		size_t nread = fread(buf, 1, sizeof(buf) - 1, f);
		if (buf[nread - 1] == '\n') {
			nread--;
			if (buf[nread - 1] == '\r') nread--;
		}
		buf[nread] = '\0';
		fclose(f);
		*error_out = buf;
		return NULL;
	}

	*error_out = NULL;
	return (struct grug_file_id*)path;
}

static void destroy_grug_file(struct grug_state* grug_state, struct grug_file_id* file) {
	(void)grug_state;
	(void)file;
}

static struct grug_entity_id* create_entity(struct grug_state* grug_state, struct grug_file_id* file, const char** error_out) {
	saved_grug_file_path = (const char*)file;

	const char *path = (const char*)file;

	if (starts_with(path, "err_runtime/game_fn_error_global_scope/")) {
		CALL_ARGLESS(grug_state, cause_game_fn_error);
	} else if (starts_with(path, "err_runtime/finished_error_does_not_leak/")) {
		CALL_ARGLESS(grug_state, get_opponent);
	} else if (starts_with(path, "ok/custom_id_transfer_between_globals/")) {
		CALL_ARGLESS(grug_state, get_opponent);
	} else if (starts_with(path, "ok/custom_id_with_digits/")) {
		CALL(grug_state, box_number, grug_number(42.0));
	} else if (starts_with(path, "ok/global_call_using_me/")) {
		CALL(grug_state, get_position, grug_id(42));
	} else if (starts_with(path, "ok/global_calls_method/")) {
		struct grug_type type = {
			.type = GRUG_TYPE_ENUM_ID,
			.data = {
				.id = {
					.name = "Vec",
					.generics_len = 1,
					.generics = (struct grug_type[]) {
						{.type = GRUG_TYPE_ENUM_NUMBER}
					}
				}
			}
		};
		CALL_ARGLESS_GENERIC(grug_state, vec_new, &type);
	} else if (starts_with(path, "ok/verify_constraints_1/")) {
		CALL_ARGLESS_GENERIC(grug_state, default, &(struct grug_type){.type = GRUG_TYPE_ENUM_BOOL});
	} else if (starts_with(path, "ok/verify_constraints_2/")) {
		struct grug_type type = {.type = GRUG_TYPE_ENUM_STRING};
		p_reg_game_fn_default(&type)(grug_state, NULL, &type);
	} else if (starts_with(path, "ok/verify_constraints_3/")) {
		// C doesn't have rvalue static promotion :(
		static struct grug_type types_array[] = {
			{.type = GRUG_TYPE_ENUM_NUMBER},
			{.type = GRUG_TYPE_ENUM_STRING}
		};
		static struct grug_type type = {0}; 
		type = (struct grug_type) {
			.type = GRUG_TYPE_ENUM_ID,
			.data = {
				.id = {
					.name = "Pair",
					.generics = types_array,
					.generics_len = 2
				}
			}
		};
		CALL_ARGLESS_GENERIC(grug_state, default, &type);
	} else if (starts_with(path, "ok/global_id/")) {
		CALL_ARGLESS(grug_state, get_opponent);
	} else if (starts_with(path, "ok/id_global_with_opponent_to_new_id/")) {
		CALL_ARGLESS(grug_state, get_opponent);
	} else if (starts_with(path, "ok/string_returned_by_game_fn_assigned_to_member/")) {
		CALL_ARGLESS(grug_state, get_os);
	} else if (starts_with(path, "code_reloading_destroyed_entity/input-D.grug")) {
		CALL_GENERIC(grug_state, identity, &(struct grug_type) {.type=GRUG_TYPE_ENUM_NUMBER}, grug_number(1.0));
	}

	*error_out = NULL;
	return (struct grug_entity_id*)42;
}

static void destroy_entity(struct grug_state* grug_state, struct grug_entity_id* entity_id) {
	(void)grug_state;
	(void)entity_id;
}

static void call_export_fn(struct grug_state* grug_state, struct grug_entity_id* entity, const char *on_fn_name, const union grug_value* args, size_t args_len) {
	(void)entity;
	(void)args_len;

	saved_on_fn_name = on_fn_name;

	const char *path = saved_grug_file_path;
	bool safe_mode = ((struct smoke_state*)grug_state)->safe_mode;

	if (starts_with(path, "mode/time_limit/")) {
		if (safe_mode) {
			p_grug_tests_runtime_error_handler("Took longer than 100 milliseconds to run", GRUG_ON_FN_TIME_LIMIT_EXCEEDED, on_fn_name, path, NULL);
		} else {
			CALL(grug_state, say, grug_string("finished"));
		}
	} else if (starts_with(path, "mode/stack_overflow/")) {
		if (safe_mode) {
			p_grug_tests_runtime_error_handler("Stack overflow, so check for accidental infinite recursion", GRUG_ON_FN_STACK_OVERFLOW, on_fn_name, path, NULL);
		} else {
			CALL(grug_state, say, grug_string("finished"));
		}
	} else if (starts_with(path, "mode/game_fn_error/")) {
		CALL_ARGLESS(grug_state, cause_game_fn_error);
		if (!safe_mode) {
			CALL(grug_state, say, grug_string("after the error"));
		}
	} else if (starts_with(path, "err_runtime/all/")) {
		p_grug_tests_runtime_error_handler("Stack overflow, so check for accidental infinite recursion", GRUG_ON_FN_STACK_OVERFLOW, on_fn_name, path, NULL);
	} else if (starts_with(path, "err_runtime/game_fn_error/")) {
		if (streq(on_fn_name, "a")) {
			if (args[0]._number == 0.0) {
				CALL_ARGLESS(grug_state, cause_game_fn_error);
			} else if (args[0]._number == 1.0) {
				union grug_value ut = CALL_ARGLESS(grug_state, utils);
				CALL(grug_state, Utils_cause_game_fn_error, ut);
			} else if (args[0]._number == 2.0) {
				CALL(grug_state, cause_game_fn_error, grug_bool(true));
			} else if (args[0]._number == 3.0) {
				union grug_value ut = CALL_ARGLESS(grug_state, utils);
				CALL(grug_state, Utils_cause_game_fn_error, ut, grug_bool(true));
			} else {
				CALL(grug_state, call_on_b_fn_number, grug_number(args[0]._number - 4.0));
			}
		} else if (streq(on_fn_name, "b")) {
			if (args[0]._number == 0.0) {
				CALL_ARGLESS(grug_state, cause_game_fn_error);
			} else if (args[0]._number == 1.0) {
				union grug_value ut = CALL_ARGLESS(grug_state, utils);
				CALL(grug_state, Utils_cause_game_fn_error, ut);
			} else if (args[0]._number == 2.0) {
				CALL(grug_state, cause_game_fn_error, grug_bool(true));
			} else {
				union grug_value ut = CALL_ARGLESS(grug_state, utils);
				CALL(grug_state, Utils_cause_game_fn_error, ut, grug_bool(true));
			}
		}
	} else if (starts_with(path, "err_runtime/game_fn_error_in_static_method/")) {
		CALL_ARGLESS(grug_state, Utils_fail);
	} else if (starts_with(path, "err_runtime/game_fn_error_once/")) {
		if (streq(on_fn_name, "a")) {
			CALL_ARGLESS(grug_state, cause_game_fn_error);
		} else {
			CALL_ARGLESS(grug_state, nothing);
		}
	} else if (starts_with(path, "err_runtime/on_fn_calls_erroring_on_fn/")) {
		if (streq(on_fn_name, "a")) {
			CALL_ARGLESS(grug_state, call_on_b_fn);
		} else {
			CALL_ARGLESS(grug_state, cause_game_fn_error);
		}
	} else if (starts_with(path, "err_runtime/on_fn_errors_after_it_calls_other_on_fn/")) {
		if (streq(on_fn_name, "a")) {
			const char* current_on_fn_name = on_fn_name;
			CALL_ARGLESS(grug_state, call_on_b_fn);
			saved_on_fn_name = current_on_fn_name;
			CALL_ARGLESS(grug_state, cause_game_fn_error);
		} else {
			CALL_ARGLESS(grug_state, nothing);
		}
	} else if (starts_with(path, "err_runtime/on_fn_method_calls_erroring_on_fn/")) {
		if (streq(on_fn_name, "a")) {
			CALL_ARGLESS(grug_state, utils);
			CALL_ARGLESS(grug_state, Utils_call_on_b_fn);
		} else {
			CALL_ARGLESS(grug_state, cause_game_fn_error);
		}
	} else if (starts_with(path, "err_runtime/stack_overflow/")) {
		p_grug_tests_runtime_error_handler("Stack overflow, so check for accidental infinite recursion", GRUG_ON_FN_STACK_OVERFLOW, on_fn_name, path, NULL);
	} else if (starts_with(path, "err_runtime/time_limit_exceeded/")) {
		p_grug_tests_runtime_error_handler("Took longer than 100 milliseconds to run", GRUG_ON_FN_TIME_LIMIT_EXCEEDED, on_fn_name, path, NULL);
	} else if (starts_with(path, "err_runtime/time_limit_exceeded_exponential_calls/")) {
		p_grug_tests_runtime_error_handler("Took longer than 100 milliseconds to run", GRUG_ON_FN_TIME_LIMIT_EXCEEDED, on_fn_name, path, NULL);
	} else if (starts_with(path, "err_runtime/time_limit_exceeded_fibonacci/")) {
		p_grug_tests_runtime_error_handler("Took longer than 100 milliseconds to run", GRUG_ON_FN_TIME_LIMIT_EXCEEDED, on_fn_name, path, NULL);
	} else if (starts_with(path, "err_runtime/reentrant_error_handler/")) {
		if (streq(on_fn_name, "a")) {
			CALL_ARGLESS(grug_state, cause_game_fn_error);
		} else {
			CALL_ARGLESS(grug_state, nothing);
			CALL(grug_state, say, grug_string("b"));
		}
	} else if (starts_with(path, "err_runtime/reentrant_error_handler_second_error/")) {
		if (streq(on_fn_name, "a")) {
			CALL_ARGLESS(grug_state, cause_game_fn_error);
		} else {
			CALL_ARGLESS(grug_state, nothing);
			CALL_ARGLESS(grug_state, cause_game_fn_error);
		}
	} else if (starts_with(path, "err_runtime/finished_error_does_not_leak/")) {
		if (streq(on_fn_name, "a")) {
			CALL_ARGLESS(grug_state, cause_game_fn_error);
		} else {
			CALL_ARGLESS(grug_state, nothing);
		}
	} else if (starts_with(path, "ok/addition_as_argument/")) {
		CALL(grug_state, initialize, grug_number(3.0));
	} else if (starts_with(path, "ok/addition_as_two_arguments/")) {
		CALL(grug_state, max, grug_number(3.0), grug_number(9.0));
	} else if (starts_with(path, "ok/addition_with_multiplication/")) {
		CALL(grug_state, initialize, grug_number(14.0));
	} else if (starts_with(path, "ok/addition_with_multiplication_2/")) {
		CALL(grug_state, initialize, grug_number(10.0));
	} else if (starts_with(path, "ok/and_argument_evaluates_both_operands/")) {
		CALL_ARGLESS(grug_state, get_false);
		CALL(grug_state, mega, grug_number(1.0), grug_number(21.0), grug_bool(true), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_bool(false), grug_number(1337.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_id(42), grug_string("foo"));
	} else if (starts_with(path, "ok/and_false_1/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/and_false_2/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/and_false_3/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/and_short_circuit/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/and_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/blocked_alrm/")) {
		CALL_ARGLESS(grug_state, blocked_alrm);
	} else if (starts_with(path, "ok/bool_logical_not_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/bool_logical_not_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/bool_returned/")) {
		CALL_ARGLESS(grug_state, get_false);
		CALL(grug_state, set_is_happy, grug_bool(false));
	} else if (starts_with(path, "ok/bool_returned_global/")) {
		CALL_ARGLESS(grug_state, get_false);
		CALL(grug_state, set_is_happy, grug_bool(false));
	} else if (starts_with(path, "ok/bool_zero_extended_if_statement/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, get_false);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/bool_zero_extended_while_statement/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, get_false);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/break/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/calls_100/")) {
		for (size_t i = 0; i < 100; i++) {
			CALL_ARGLESS(grug_state, nothing);
		}
	} else if (starts_with(path, "ok/calls_1000/")) {
		for (size_t i = 0; i < 1000; i++) {
			CALL_ARGLESS(grug_state, nothing);
		}
	} else if (starts_with(path, "ok/calls_in_call/")) {
		CALL(grug_state, max, grug_number(1.0), grug_number(2.0));
		CALL(grug_state, max, grug_number(3.0), grug_number(4.0));
		CALL(grug_state, max, grug_number(2.0), grug_number(4.0));
		CALL(grug_state, initialize, grug_number(4.0));
	} else if (starts_with(path, "ok/comment_above_block/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/comment_above_block_twice/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/comment_above_helper_fn/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/comment_above_on_fn/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/comment_between_statements/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/comment_lone_block/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/comment_lone_block_at_end/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/comment_lone_global/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/continue/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/custom_id_transfer_between_globals/")) {
		CALL(grug_state, set_opponent, grug_id(69));
	} else if (starts_with(path, "ok/division_negative_result/")) {
		CALL(grug_state, initialize, grug_number(-2.5));
	} else if (starts_with(path, "ok/division_positive_result/")) {
		CALL(grug_state, initialize, grug_number(2.5));
	} else if (starts_with(path, "ok/double_negation_with_parentheses/")) {
		CALL(grug_state, initialize, grug_number(2.0));
	} else if (starts_with(path, "ok/double_not_with_parentheses/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/else_after_else_if_false/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/else_after_else_if_true/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/else_false/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/else_if_false/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/else_if_true/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/else_true/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/empty_line/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/entity_and_resource_as_subexpression/")) {
		CALL(grug_state, initialize_bool,
			grug_bool(
				CALL(grug_state, has_resource, grug_string("ok/entity_and_resource_as_subexpression/foo.txt"))._bool
				&& CALL(grug_state, has_string, grug_string("bar"))._bool
				&& CALL(grug_state, has_entity, grug_string("ok:baz"))._bool
			)
		);
	} else if (starts_with(path, "ok/entity_duplicate/")) {
		CALL(grug_state, spawn, grug_string("ok:foo"));
		CALL(grug_state, spawn, grug_string("ok:bar"));
		CALL(grug_state, spawn, grug_string("ok:bar"));
		CALL(grug_state, spawn, grug_string("ok:baz"));
	} else if (starts_with(path, "ok/entity_in_on_fn/")) {
		CALL(grug_state, spawn, grug_string("ok:foo"));
	} else if (starts_with(path, "ok/entity_in_on_fn_with_mod_specified/")) {
		CALL(grug_state, spawn, grug_string("wow:foo"));
	} else if (starts_with(path, "ok/entity_method/")) {
		CALL(grug_state, d_double, grug_id(42), grug_number(21));
		CALL(grug_state, set_is_happy, grug_bool(true));
	} else if (starts_with(path, "ok/eq_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/eq_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/evaluation_order_is_left_to_right_1/")) {
		CALL_ARGLESS(grug_state, eval_order_1);
		CALL_ARGLESS(grug_state, eval_order_2);
		CALL(grug_state, initialize, grug_number(3.0));
	} else if (starts_with(path, "ok/evaluation_order_is_left_to_right_2/")) {
		CALL_ARGLESS(grug_state, eval_order_1);
		CALL_ARGLESS(grug_state, eval_order_2);
		CALL(grug_state, max, grug_number(1.0), grug_number(2.0));
	} else if (starts_with(path, "ok/evaluation_order_is_left_to_right_3/")) {
		CALL(grug_state, initialize, grug_number(3.0));
	} else if (starts_with(path, "ok/evaluation_order_is_left_to_right_4/")) {
		CALL(grug_state, max, grug_number(1.0), grug_number(2.0));
	} else if (starts_with(path, "ok/f32_addition/")) {
		CALL(grug_state, sin, grug_number(6.0));
	} else if (starts_with(path, "ok/f32_argument/")) {
		CALL(grug_state, sin, grug_number(4.0));
	} else if (starts_with(path, "ok/f32_division/")) {
		CALL(grug_state, sin, grug_number(0.5));
	} else if (starts_with(path, "ok/f32_eq_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/f32_eq_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/f32_ge_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/f32_ge_true_1/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/f32_ge_true_2/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/f32_global_variable/")) {
		CALL(grug_state, sin, grug_number(4.0));
	} else if (starts_with(path, "ok/f32_gt_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/f32_gt_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/f32_le_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/f32_le_true_1/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/f32_le_true_2/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/f32_local_variable/")) {
		CALL(grug_state, sin, grug_number(4.0));
	} else if (starts_with(path, "ok/f32_lt_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/f32_lt_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/f32_multiplication/")) {
		CALL(grug_state, sin, grug_number(8.0));
	} else if (starts_with(path, "ok/f32_ne_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/f32_negated/")) {
		CALL(grug_state, sin, grug_number(-4.0));
	} else if (starts_with(path, "ok/f32_ne_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/f32_passed_to_helper_fn/")) {
		CALL(grug_state, sin, grug_number(42.0));
	} else if (starts_with(path, "ok/f32_passed_to_on_fn/")) {
		CALL(grug_state, sin, grug_number(42.0));
	} else if (starts_with(path, "ok/f32_passing_sin_to_cos/")) {
		CALL(grug_state, cos, CALL(grug_state, sin, grug_number(4.0)));
	} else if (starts_with(path, "ok/f32_subtraction/")) {
		CALL(grug_state, sin, grug_number(-2.0));
	} else if (starts_with(path, "ok/fibonacci/")) {
		CALL(grug_state, initialize, grug_number(55.0));
	} else if (starts_with(path, "ok/ge_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/ge_true_1/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/ge_true_2/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/generic_static_method/")) {
		union grug_value vec = CALL_ARGLESS(grug_state, vec_new);
		CALL(grug_state, vec_push, vec, grug_number(7.0));
	} else if (starts_with(path, "ok/generic_type_as_operand_1/")) {
		struct grug_type type = {
			.type = GRUG_TYPE_ENUM_NUMBER,
		};
		union grug_value box = CALL_GENERIC(grug_state, box, &type, grug_number(25));
		CALL_GENERIC(grug_state, box_get, &type, box);
		CALL_GENERIC(grug_state, box, &type, grug_number(-25));
	} else if (starts_with(path, "ok/generic_type_as_operand_2/")) {
		struct grug_type type = {
			.type = GRUG_TYPE_ENUM_BOOL,
		};
		union grug_value box = CALL_GENERIC(grug_state, box, &type, grug_bool(true));
		CALL_GENERIC(grug_state, box_get, &type, box);
		CALL_GENERIC(grug_state, box, &type, grug_bool(false));
	} else if (starts_with(path, "ok/generic_type_as_operand_3/")) {
		struct grug_type type = {
			.type = GRUG_TYPE_ENUM_BOOL,
		};
		union grug_value box = CALL_GENERIC(grug_state, box, &type, grug_bool(false));
		CALL_GENERIC(grug_state, box_get, &type, box);
		CALL_GENERIC(grug_state, box, &type, grug_bool(false));
	} else if (starts_with(path, "ok/generic_type_as_operand_4/")) {
		struct grug_type type = {
			.type = GRUG_TYPE_ENUM_NUMBER,
		};
		union grug_value box = CALL_GENERIC(grug_state, box, &type, grug_number(25.0));
		CALL_GENERIC(grug_state, box_get, &type, box);
		CALL_GENERIC(grug_state, box, &type, grug_number(117.0));
	} else if (starts_with(path, "ok/logical_argument_after_other_arguments/")) {
		CALL_ARGLESS(grug_state, get_false);
		CALL_ARGLESS(grug_state, get_false);
		CALL(grug_state, mega, grug_number(1.0), grug_number(21.0), grug_bool(true), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_bool(false), grug_number(1337.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_id(42), grug_string("foo"));
	} else if (starts_with(path, "ok/logical_arguments_in_both_bool_positions/")) {
		CALL_ARGLESS(grug_state, get_false);
		CALL_ARGLESS(grug_state, get_false);
		CALL(grug_state, mega, grug_number(1.0), grug_number(21.0), grug_bool(true), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_bool(true), grug_number(1337.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_id(42), grug_string("foo"));
	} else if (starts_with(path, "ok/or_argument_evaluates_both_operands/")) {
		CALL_ARGLESS(grug_state, get_false);
		CALL(grug_state, mega, grug_number(1.0), grug_number(21.0), grug_bool(true), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_bool(false), grug_number(1337.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_id(42), grug_string("foo"));
	} else if (starts_with(path, "ok/or_chain_argument_evaluates_all_operands/")) {
		CALL_ARGLESS(grug_state, get_false);
		CALL_ARGLESS(grug_state, get_false);
		CALL(grug_state, mega, grug_number(1.0), grug_number(21.0), grug_bool(true), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_bool(false), grug_number(1337.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_id(42), grug_string("foo"));
	} else if (starts_with(path, "ok/reg_fn_without_generic_fallback/")) {
		struct grug_type types[] = {{.type = GRUG_TYPE_ENUM_NUMBER}, {.type = GRUG_TYPE_ENUM_NUMBER}};
		p_reg_game_fn_specialized(types)(grug_state, (const union grug_value[]){grug_number(1.0), grug_number(2.0)}, types);
	} else if (starts_with(path, "ok/constraint_implementors_refer_to_each_other/")) {
		CALL_GENERIC(grug_state, show, &(struct grug_type){.type = GRUG_TYPE_ENUM_NUMBER}, grug_number(1.0));
		CALL_GENERIC(grug_state, show, &(struct grug_type){.type = GRUG_TYPE_ENUM_BOOL}, grug_bool(true));
	} else if (starts_with(path, "ok/generic_return_type/")) {
		CALL_GENERIC(grug_state, identity, &(struct grug_type){.type = GRUG_TYPE_ENUM_STRING}, grug_string("foo"));
	} else if (starts_with(path, "ok/generic_type_as_operand_5/")) {
		struct grug_type type = {
			.type = GRUG_TYPE_ENUM_NUMBER,
		};
		union grug_value first  = CALL_ARGLESS_GENERIC(grug_state, default, &type);
		union grug_value second = CALL_ARGLESS_GENERIC(grug_state, default, &type);
		CALL_GENERIC(grug_state, identity, &type, grug_number(first._number + second._number));
	} else if (starts_with(path, "ok/generics_simple/")) {
		if (streq(on_fn_name, "a")) {
			struct grug_type type = {
				.type = GRUG_TYPE_ENUM_NUMBER,
			};
			union grug_value vec = CALL_ARGLESS_GENERIC(grug_state, vec_new, &type);
			CALL_GENERIC(grug_state, vec_push, &type, vec, grug_number(30));
			CALL_GENERIC(grug_state, vec_push, &type, vec, grug_number(10));
			CALL_GENERIC(grug_state, vec_push, &type, vec, grug_number(15));
			CALL_GENERIC(grug_state, vec_push, &type, vec, grug_number(25));
			CALL_GENERIC(grug_state, vec_insert, &type, vec, grug_number(1), grug_number(3));

			CALL_GENERIC(grug_state, vec_pop, &type, vec);
			CALL_GENERIC(grug_state, vec_pop, &type, vec);
			CALL_GENERIC(grug_state, vec_pop, &type, vec);
		} else if (streq(on_fn_name, "b")) {
			struct grug_type type = {
				.type = GRUG_TYPE_ENUM_STRING,
			};
			union grug_value vec = CALL_ARGLESS_GENERIC(grug_state, vec_new, &type);
			CALL_GENERIC(grug_state, vec_push, &type, vec, grug_string("Hello"));
			CALL_GENERIC(grug_state, vec_push, &type, vec, grug_string("World"));
			CALL_GENERIC(grug_state, vec_push, &type, vec, grug_string("I'm"));
			CALL_GENERIC(grug_state, vec_push, &type, vec, grug_string("here"));
			CALL_GENERIC(grug_state, vec_insert, &type, vec, grug_number(3), grug_string("not"));

			CALL_GENERIC(grug_state, vec_pop, &type, vec);
			CALL_GENERIC(grug_state, vec_pop, &type, vec);
			CALL_GENERIC(grug_state, vec_pop, &type, vec);
		} else if (streq(on_fn_name, "c")) {
			struct grug_type type = {
				.type = GRUG_TYPE_ENUM_BOOL,
			};
			union grug_value vec = CALL_ARGLESS_GENERIC(grug_state, vec_new, &type);
			CALL_GENERIC(grug_state, vec_push, &type, vec, grug_bool(true));
			CALL_GENERIC(grug_state, vec_push, &type, vec, grug_bool(false));
			CALL_GENERIC(grug_state, vec_push, &type, vec, grug_bool(true));
			CALL_GENERIC(grug_state, vec_push, &type, vec, grug_bool(false));
			CALL_GENERIC(grug_state, vec_insert, &type, vec, grug_number(3), grug_bool(true));

			CALL_GENERIC(grug_state, vec_pop, &type, vec);
			CALL_GENERIC(grug_state, vec_pop, &type, vec);
		}
	} else if (starts_with(path, "ok/generics_simple_2/")) {
		struct grug_type type[2] = {
			{
				.type = GRUG_TYPE_ENUM_NUMBER,
			},
			{
				.type = GRUG_TYPE_ENUM_STRING,
			}
		};
		union grug_value pair   = CALL_GENERIC(grug_state, make_pair, type, grug_number(25), grug_string("Hello"));
		CALL_GENERIC(grug_state, pair_second, type, pair);
		CALL_GENERIC(grug_state, pair_first , type, pair);
	} else if (starts_with(path, "ok/generic_host_fn_call_site_generics/")) {
		struct grug_type type_number = {
			.type = GRUG_TYPE_ENUM_NUMBER,
		};
		struct grug_type type_string = {
			.type = GRUG_TYPE_ENUM_STRING,
		};
		CALL_GENERIC(grug_state, box, &type_number, grug_number(1));
		CALL_GENERIC(grug_state, box, &type_string, grug_string("two"));
	} else if (starts_with(path, "ok/generic_host_fn_call_site_generics_pair/")) {
		struct grug_type type_number_string[2] = {
			{
				.type = GRUG_TYPE_ENUM_NUMBER,
			},
			{
				.type = GRUG_TYPE_ENUM_STRING,
			}
		};
		CALL_GENERIC(grug_state, make_pair, type_number_string, grug_number(1), grug_string("two"));

		struct grug_type type_bool_bool[2] = {
			{
				.type = GRUG_TYPE_ENUM_BOOL,
			},
			{
				.type = GRUG_TYPE_ENUM_BOOL,
			}
		};
		CALL_GENERIC(grug_state, make_pair, type_bool_bool, grug_bool(true), grug_bool(false));
	} else if (starts_with(path, "ok/global_call_using_me/")) {
		CALL(grug_state, set_position, grug_id(1337));
	} else if (starts_with(path, "ok/global_can_use_earlier_global/")) {
		CALL(grug_state, initialize, grug_number(5.0));
	} else if (starts_with(path, "ok/global_containing_negation/")) {
		CALL(grug_state, initialize, grug_number(-2.0));
	} else if (starts_with(path, "ok/global_id/")) {
		CALL(grug_state, set_opponent, grug_id(69));
	} else if (starts_with(path, "ok/global_parentheses/")) {
		CALL(grug_state, initialize, grug_number(14.0));
	} else if (starts_with(path, "ok/globals/")) {
		CALL(grug_state, initialize, grug_number(420.0));
		CALL(grug_state, initialize, grug_number(1337.0));
	} else if (starts_with(path, "ok/gt_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/gt_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/helper_fn/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/helper_fn_called_in_if/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/helper_fn_called_indirectly/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/helper_fn_overwriting_param/")) {
		CALL(grug_state, initialize, grug_number(20.0));
		CALL(grug_state, sin, grug_number(30.0));
	} else if (starts_with(path, "ok/helper_fn_returning_void_has_no_return/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/helper_fn_returning_void_returns_void/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/helper_fn_same_param_name_as_on_fn/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/helper_fn_same_param_name_as_other_helper_fn/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/i32_max/")) {
		CALL(grug_state, initialize, grug_number(2147483647.0));
	} else if (starts_with(path, "ok/i32_min/")) {
		CALL(grug_state, initialize, grug_number(-2147483648.0));
	} else if (starts_with(path, "ok/i32_negated/")) {
		CALL(grug_state, initialize, grug_number(-42.0));
	} else if (starts_with(path, "ok/i32_negative_is_smaller_than_positive/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/id_binary_expr_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/id_binary_expr_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/id_local_variable_get_and_set/")) {
		CALL(grug_state, set_opponent, CALL_ARGLESS(grug_state, get_opponent));
	} else if (starts_with(path, "ok/if_false/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/if_true/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/le_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/le_true_1/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/le_true_2/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/local_id_can_be_reassigned/")) {
		CALL_ARGLESS(grug_state, get_opponent);
		CALL_ARGLESS(grug_state, get_opponent);
	} else if (starts_with(path, "ok/lt_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/lt_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/max_args/")) {
		CALL(grug_state, mega, grug_number(1.0), grug_number(21.0), grug_bool(true), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_bool(false), grug_number(1337.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_id(42), grug_string("foo"));
	} else if (starts_with(path, "ok/me/")) {
		CALL(grug_state, set_d, grug_id(42));
	} else if (starts_with(path, "ok/me_assigned_to_local_variable/")) {
		CALL(grug_state, set_d, grug_id(42));
	} else if (starts_with(path, "ok/me_passed_to_helper_fn/")) {
		CALL(grug_state, set_d, grug_id(42));
	} else if (starts_with(path, "ok/method_return_value/")) {
		GRUG_TYPE_ID vec = CALL_ARGLESS(grug_state, vec_new)._id;
		CALL(grug_state, vec_push, grug_id(vec), grug_number(41));
		CALL(grug_state, vec_pop, grug_id(vec));
	} else if (starts_with(path, "ok/method_simple/")) {
		GRUG_TYPE_ID vec = CALL_ARGLESS(grug_state, vec_new)._id;
		CALL(grug_state, vec_push, grug_id(vec), grug_number(30));
		CALL(grug_state, vec_push, grug_id(vec), grug_number(10));
		CALL(grug_state, vec_push, grug_id(vec), grug_number(15));
		CALL(grug_state, vec_push, grug_id(vec), grug_number(25));
		CALL(grug_state, vec_insert, grug_id(vec), grug_number(1), grug_number(3));

		CALL(grug_state, vec_pop, grug_id(vec));
		CALL(grug_state, vec_pop, grug_id(vec));
		CALL(grug_state, vec_pop, grug_id(vec));
	} else if (starts_with(path, "ok/multiplication_as_two_arguments/")) {
		CALL(grug_state, max, grug_number(6.0), grug_number(20.0));
	} else if (starts_with(path, "ok/ne_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/ne_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/negate_parenthesized_expr/")) {
		CALL(grug_state, initialize, grug_number(-5.0));
	} else if (starts_with(path, "ok/negative_literal/")) {
		CALL(grug_state, initialize, grug_number(-42.0));
	} else if (starts_with(path, "ok/nested_break/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/nested_continue/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/no_empty_line_between_statements/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/on_fn/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/on_fn_calling_game_fn_nothing/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/on_fn_calling_game_fn_nothing_twice/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/on_fn_calling_game_fn_plt_order/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, magic);
		CALL(grug_state, initialize, grug_number(42.0));
		CALL_GENERIC(grug_state, identity, (struct grug_type[]) {{.type = GRUG_TYPE_ENUM_NUMBER}}, grug_number(69.0));
		CALL(grug_state, max, grug_number(1337.0), grug_number(8192.0));
	} else if (starts_with(path, "ok/on_fn_calling_helper_fns/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL(grug_state, initialize, grug_number(42.0));
	} else if (starts_with(path, "ok/on_fn_calling_no_game_fn/")) {
	} else if (starts_with(path, "ok/on_fn_calling_no_game_fn_but_with_addition/")) {
	} else if (starts_with(path, "ok/on_fn_calling_no_game_fn_but_with_global/")) {
	} else if (starts_with(path, "ok/on_fn_overwriting_param/")) {
		CALL(grug_state, initialize, grug_number(20.0));
		CALL(grug_state, sin, grug_number(30));
	} else if (starts_with(path, "ok/on_fn_parameter_named_like_a_temp/")) {
		CALL(grug_state, initialize, grug_number(13.0));
	} else if (starts_with(path, "ok/on_fn_passing_argument_to_helper_fn/")) {
		CALL(grug_state, initialize, grug_number(42.0));
	} else if (starts_with(path, "ok/on_fn_passing_magic_to_initialize/")) {
		CALL(grug_state, initialize, CALL_ARGLESS(grug_state, magic));
	} else if (starts_with(path, "ok/on_fn_three/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/on_fn_three_unused_first/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/on_fn_three_unused_second/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/on_fn_three_unused_third/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/opaque_id_as_generic/")) {
		struct grug_type type = {
			.type = GRUG_TYPE_ENUM_ID,
			.data = {
				.id = {
					.name = "Position",
					.generics_len = 0,
				}
			}
		};
		union grug_value position = CALL(grug_state, get_position, grug_id(42));
		union grug_value box = CALL_GENERIC(grug_state, box, &type, position);
		CALL(grug_state, set_position, CALL_GENERIC(grug_state, box_get, &type, box));
	} else if (starts_with(path, "ok/optional_resource/")) {
		union grug_value result = CALL(grug_state, has_optional_resource, grug_string("ok/optional_resource/foo.txt"));
		CALL(grug_state, initialize_bool, result);
	} else if (starts_with(path, "ok/or_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/or_short_circuit/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/or_true_1/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/or_true_2/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/or_true_3/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/pass_string_argument_to_game_fn/")) {
		CALL(grug_state, say, grug_string("foo"));
	} else if (starts_with(path, "ok/pass_string_argument_to_helper_fn/")) {
		CALL(grug_state, say, grug_string("foo"));
	} else if (starts_with(path, "ok/print_csv/")) {
		CALL(grug_state, print_csv, grug_string("ok/print_csv/foo.csv"));
	} else if (starts_with(path, "ok/resource_and_entity/")) {
		CALL(grug_state, draw, grug_string("ok/resource_and_entity/foo.txt"));
		CALL(grug_state, spawn, grug_string("ok:foo"));
	} else if (starts_with(path, "ok/resource_can_contain_dot_1/")) {
		CALL(grug_state, draw, grug_string("ok/resource_can_contain_dot_1/.foo"));
	} else if (starts_with(path, "ok/resource_can_contain_dot_2/")) {
		CALL(grug_state, draw, grug_string("ok/resource_can_contain_dot_2/foo.bar"));
	} else if (starts_with(path, "ok/resource_can_contain_dot_dot_1/")) {
		CALL(grug_state, draw, grug_string("ok/resource_can_contain_dot_dot_1/..foo"));
	} else if (starts_with(path, "ok/resource_can_contain_dot_dot_2/")) {
		CALL(grug_state, draw, grug_string("ok/resource_can_contain_dot_dot_2/foo..bar"));
	} else if (starts_with(path, "ok/resource_can_contain_dot_dot_3/")) {
		CALL(grug_state, draw, grug_string("ok/..a"));
	} else if (starts_with(path, "ok/resource_can_contain_dot_dot_dot/")) {
		CALL(grug_state, draw, grug_string("ok/resource_can_contain_dot_dot_dot/...foo"));
	} else if (starts_with(path, "ok/resource_duplicate/")) {
		CALL(grug_state, draw, grug_string("ok/resource_duplicate/foo.txt"));
		CALL(grug_state, draw, grug_string("ok/resource_duplicate/bar.txt"));
		CALL(grug_state, draw, grug_string("ok/resource_duplicate/bar.txt"));
		CALL(grug_state, draw, grug_string("ok/resource_duplicate/baz.txt"));
	} else if (starts_with(path, "ok/resource_is_a_directory/")) {
		CALL(grug_state, draw, grug_string("ok/resource_is_a_directory"));
	} else if (starts_with(path, "ok/return/")) {
		CALL(grug_state, initialize, grug_number(42.0));
	} else if (starts_with(path, "ok/return_from_on_fn/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/return_from_on_fn_minimal/")) {
	} else if (starts_with(path, "ok/return_with_no_value/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/same_variable_name_in_different_functions/")) {
		CALL(grug_state, initialize, grug_number(42.0));
		CALL(grug_state, initialize, grug_number(69.0));
	} else if (starts_with(path, "ok/spawn_d/")) {
		CALL(grug_state, spawn_d, grug_string("ok:input"));
	} else if (starts_with(path, "ok/spill_args_to_game_fn/")) {
		CALL(grug_state, motherload, grug_number(1.0), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(1.0), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_id(42), grug_number(9.0));
	} else if (starts_with(path, "ok/spill_args_to_game_fn_subless/")) {
		CALL(grug_state, motherload_subless, grug_number(1.0), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(1.0), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_number(9.0), grug_id(42), grug_number(10.0));
	} else if (starts_with(path, "ok/spill_args_to_helper_fn/")) {
		CALL(grug_state, motherload, grug_number(1.0), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(1.0), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_id(42), grug_number(9.0));
	} else if (starts_with(path, "ok/spill_args_to_helper_fn_32_bit_f32/")) {
		CALL(grug_state, offset_32_bit_f32, grug_string("1"), grug_string("2"), grug_string("3"), grug_string("4"), grug_string("5"), grug_string("6"), grug_string("7"), grug_string("8"), grug_string("9"), grug_string("10"), grug_string("11"), grug_string("12"), grug_string("13"), grug_string("14"), grug_string("15"), grug_number(1.0), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_number(1.0));
	} else if (starts_with(path, "ok/spill_args_to_helper_fn_32_bit_i32/")) {
		CALL(grug_state, offset_32_bit_i32, grug_number(1.0), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_number(9.0), grug_number(10.0), grug_number(11.0), grug_number(12.0), grug_number(13.0), grug_number(14.0), grug_number(15.0), grug_number(16.0), grug_number(17.0), grug_number(18.0), grug_number(19.0), grug_number(20.0), grug_number(21.0), grug_number(22.0), grug_number(23.0), grug_number(24.0), grug_number(25.0), grug_number(26.0), grug_number(27.0), grug_number(28.0), grug_number(29.0), grug_number(30.0), grug_number(1.0), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_number(5.0), grug_number(6.0));
	} else if (starts_with(path, "ok/spill_args_to_helper_fn_32_bit_string/")) {
		CALL(grug_state, offset_32_bit_string, grug_number(1.0), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_number(9.0), grug_number(10.0), grug_number(11.0), grug_number(12.0), grug_number(13.0), grug_number(14.0), grug_number(15.0), grug_number(16.0), grug_number(17.0), grug_number(18.0), grug_number(19.0), grug_number(20.0), grug_number(21.0), grug_number(22.0), grug_number(23.0), grug_number(24.0), grug_number(25.0), grug_number(26.0), grug_number(27.0), grug_number(28.0), grug_number(29.0), grug_number(30.0), grug_string("1"), grug_string("2"), grug_string("3"), grug_string("4"), grug_string("5"), grug_number(1.0));
	} else if (starts_with(path, "ok/spill_args_to_helper_fn_subless/")) {
		CALL(grug_state, motherload_subless, grug_number(1.0), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(1.0), grug_number(2.0), grug_number(3.0), grug_number(4.0), grug_number(5.0), grug_number(6.0), grug_number(7.0), grug_number(8.0), grug_number(9.0), grug_id(42), grug_number(10.0));
	} else if (starts_with(path, "ok/stack_16_byte_alignment/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL(grug_state, initialize, grug_number(42.0));
	} else if (starts_with(path, "ok/stack_16_byte_alignment_midway/")) {
		CALL(grug_state, initialize, grug_number(CALL_ARGLESS(grug_state, magic)._number + 42.0));
	} else if (starts_with(path, "ok/state_is_not_null/")) {
		CALL_ARGLESS(grug_state, assert_state_is_not_null);
	} else if (starts_with(path, "ok/state_is_not_null_of_method/")) {
		GRUG_TYPE_ID utils = CALL_ARGLESS(grug_state, utils)._id;
		CALL(grug_state, Utils_assert_state_is_not_null, grug_id(utils));
	} else if (starts_with(path, "ok/static_method_simple/")) {
		union grug_value x = CALL_ARGLESS(grug_state, vec_new);
		CALL(grug_state, vec_push, x, grug_number(30.0));
		CALL(grug_state, vec_push, x, grug_number(10.0));
		CALL(grug_state, vec_pop, x);
	} else if (starts_with(path, "ok/static_method_with_argument/")) {
		union grug_value x = CALL(grug_state, vec_with_capacity, grug_number(8.0));
		CALL(grug_state, vec_push, x, grug_number(42.0));
	} else if (starts_with(path, "ok/static_method_on_entity/")) {
		CALL_ARGLESS(grug_state, d_magic);
		CALL(grug_state, set_is_happy, grug_bool(true));
	} else if (starts_with(path, "ok/string_can_be_passed_to_helper_fn/")) {
		CALL(grug_state, say, grug_string("foo"));
	} else if (starts_with(path, "ok/string_duplicate/")) {
		CALL(grug_state, talk, grug_string("foo"), grug_string("bar"), grug_string("bar"), grug_string("baz"));
	} else if (starts_with(path, "ok/string_eq_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/string_eq_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/string_eq_true_empty/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/string_ne_false/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/string_ne_false_empty/")) {
		CALL(grug_state, initialize_bool, grug_bool(false));
	} else if (starts_with(path, "ok/string_ne_true/")) {
		CALL(grug_state, initialize_bool, grug_bool(true));
	} else if (starts_with(path, "ok/string_returned_by_game_fn/")) {
		CALL(grug_state, has_string, CALL_ARGLESS(grug_state, get_os));
	} else if (starts_with(path, "ok/string_returned_by_game_fn_assigned_to_member/")) {
		CALL(grug_state, has_string, grug_string("foo"));
	} else if (starts_with(path, "ok/string_returned_by_helper_fn/")) {
		CALL(grug_state, has_string, grug_string("foo"));
	} else if (starts_with(path, "ok/string_returned_by_helper_fn_from_game_fn/")) {
		CALL(grug_state, has_string, CALL_ARGLESS(grug_state, get_os));
	} else if (starts_with(path, "ok/sub_rsp_32_bits_local_variables_i32/")) {
		for (int32_t n = 1; n <= 30; n++) {
			CALL(grug_state, initialize, grug_number(30.0));
		}
	} else if (starts_with(path, "ok/sub_rsp_32_bits_local_variables_id/")) {
		for (size_t i = 0; i < 15; i++) {
			CALL(grug_state, set_d, grug_id(42));
		}
	} else if (starts_with(path, "ok/subtraction_negative_result/")) {
		CALL(grug_state, initialize, grug_number(-3.0));
	} else if (starts_with(path, "ok/subtraction_positive_result/")) {
		CALL(grug_state, initialize, grug_number(3.0));
	} else if (starts_with(path, "ok/variable/")) {
		CALL(grug_state, initialize, grug_number(42.0));
	} else if (starts_with(path, "ok/variable_does_not_shadow_in_different_if_statement/")) {
		CALL(grug_state, initialize, grug_number(42.0));
		CALL(grug_state, initialize, grug_number(69.0));
	} else if (starts_with(path, "ok/variable_reassignment/")) {
		CALL(grug_state, initialize, grug_number(69.0));
	} else if (starts_with(path, "ok/variable_reassignment_does_not_dealloc_outer_variable/")) {
		CALL(grug_state, initialize, grug_number(69.0));
	} else if (starts_with(path, "ok/variable_string_global/")) {
		CALL(grug_state, say, grug_string("foo"));
	} else if (starts_with(path, "ok/variable_string_local/")) {
		CALL(grug_state, say, grug_string("foo"));
	} else if (starts_with(path, "ok/void_function_early_return/")) {
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/while_false/")) {
		CALL_ARGLESS(grug_state, nothing);
		CALL_ARGLESS(grug_state, nothing);
	} else if (starts_with(path, "ok/write_to_global_variable/")) {
		CALL(grug_state, max, grug_number(43.0), grug_number(69.0));
	} else if (starts_with(path, "code_reloading/input-D.grug")) {
		CALL(grug_state, initialize, grug_number(update_called ? 2.0 : 1.0));
		update_called = false;
	} else if (starts_with(path, "reloading_empty_file/input-D.grug")) {
		CALL(grug_state, initialize, grug_number(1.0));
		update_called = false;
	} else {
		FATAL("Error: add an elif for path '%s'\n", path);
	}
}

static char tests_dir_path[] = "tests";

// Fill `buf` with `path` prefixed by `tests_dir_path`. 
static const char *prefix_buf(const char *path, char *buf) {
	char *p = buf;

	// buf = tests_dir_path
	size_t tests_dir_path_len = strlen(tests_dir_path);
	memcpy(p, tests_dir_path, tests_dir_path_len);
	p += tests_dir_path_len;

	// buf = tests_dir_path + "/"
	*p = '/';
	p++;

	// buf = tests_dir_path + "/" + path
	size_t path_len = strlen(path);
	memcpy(p, path, path_len);
	p += path_len;

	// Null terminate
	*p = '\0';

	return buf;
}

static void check(int status, const char *fn_name, const char *msg) {
	if (status < 0) {
		perror(fn_name);
		if (msg) fprintf(stderr, "Error message: '%s'\n", msg);
		exit(EXIT_FAILURE);
	}
}

static void check_null(void *ptr, const char *fn_name, const char *msg) {
	if (ptr == NULL) {
		perror(fn_name);
		if (msg) fprintf(stderr, "Error message: '%s'\n", msg);
		exit(EXIT_FAILURE);
	}
}

// Returns a temporary static string that has `path` prefixed with `tests_dir_path`. 
static const char *prefix(const char *path) {
	static char buf[4096];
	return prefix_buf(path, buf);
}

static size_t read_file(const char *path, uint8_t *bytes) {
	FILE *f = fopen(prefix(path), "r");
	check_null(f, "fopen", prefix(path));

	check(fseek(f, 0, SEEK_END), "fseek", NULL);

	long ftell_result = ftell(f);
	check((int)ftell_result, "ftell", NULL);

	check(fseek(f, 0, SEEK_SET), "fseek", NULL);
	size_t len = fread(bytes, 1, (size_t)ftell_result, f);

	if (ferror(f)) {
		FATAL("Error: fread error\n");
	}

	if (fclose(f) == EOF) {
		perror("fclose");
		exit(EXIT_FAILURE);
	}

	if (len == 0) {
		return 0;
	}

	bytes[len] = '\0';

	return len;
}

static bool grug_to_json(struct grug_state* grug_state, const char *input_grug_buffer, char *output_json_buffer, size_t output_buffer_len) {
	(void)grug_state;
	(void)input_grug_buffer;

	// Construct path to expected.json by replacing filename in saved_grug_file_path
	char expected_json_path[1024] = {0};
	size_t saved_path_len = strlen(saved_grug_file_path);
	if (saved_path_len >= sizeof(expected_json_path)) {
		return true;
	}
	memcpy(expected_json_path, saved_grug_file_path, saved_path_len + 1);

	char *last_slash = strrchr(expected_json_path, '/');
	assert(last_slash);
		*(last_slash + 1) = '\0';

	const char *filename = "expected.json";
	size_t dir_len = strlen(expected_json_path);
	size_t file_len = strlen(filename);
	
	if (dir_len + file_len >= sizeof(expected_json_path)) {
		return true;
	}
	memcpy(expected_json_path + dir_len, filename, file_len + 1);

	// Read the actual expected JSON into the output buffer
	size_t bytes_read = read_file(expected_json_path, (uint8_t *)output_json_buffer);
	if (bytes_read >= output_buffer_len) {
		return true;
	}
	output_json_buffer[bytes_read] = '\0';

	return false;
}

static bool grug_to_grir(struct grug_state* grug_state, const char *file_path, const char *input_grug_buffer, char *output_grir_buffer, size_t output_buffer_len) {
	(void)grug_state;
	(void)file_path;
	(void)input_grug_buffer;

	// Construct path to expected.grir by replacing filename in saved_grug_file_path
	char expected_grir_path[1024] = {0};
	size_t saved_path_len = strlen(saved_grug_file_path);
	if (saved_path_len >= sizeof(expected_grir_path)) {
		return true;
	}
	memcpy(expected_grir_path, saved_grug_file_path, saved_path_len + 1);

	char *last_slash = strrchr(expected_grir_path, '/');
	assert(last_slash);
		*(last_slash + 1) = '\0';

	const char *filename = "expected.grir";
	size_t dir_len = strlen(expected_grir_path);
	size_t file_len = strlen(filename);

	if (dir_len + file_len >= sizeof(expected_grir_path)) {
		return true;
	}
	memcpy(expected_grir_path + dir_len, filename, file_len + 1);

	// Read the actual expected IR into the output buffer
	size_t bytes_read = read_file(expected_grir_path, (uint8_t *)output_grir_buffer);
	if (bytes_read >= output_buffer_len) {
		return true;
	}
	output_grir_buffer[bytes_read] = '\0';

	return false;
}

static bool json_to_grug(struct grug_state* grug_state, const char *input_json_buffer, char *output_grug_buffer, size_t output_buffer_len) {
	(void)grug_state;
	(void)input_json_buffer;

	// Read the original .grug file back into the output buffer
	size_t bytes_read = read_file(saved_grug_file_path, (uint8_t *)output_grug_buffer);
	if (bytes_read >= output_buffer_len) {
		return true;
	}
	output_grug_buffer[bytes_read] = '\0';

	return false;
}

static void game_fn_error(struct grug_state* grug_state, const char *message) {
	(void)grug_state;
	p_grug_tests_runtime_error_handler(message, GRUG_ON_FN_GAME_FN_ERROR, saved_on_fn_name, saved_grug_file_path, NULL);
}

static void* load_sym(void *h, const char *name) {
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wpedantic"
	void* p = load_symbol(h, name);
	if (!p) {
		fprintf(stderr, "Failed to load '%s'\n", name);
		exit(EXIT_FAILURE);
	}
	return p;
	#pragma GCC diagnostic pop
}

static void load_tests_library(void) {
	#ifndef BUILD_DIR
	#define BUILD_DIR "build"
	#endif

	#if defined(__linux__)
	#define LIBNAME "libtests.so"
	#elif defined(WIN32)
	#define LIBNAME "tests.dll"
	#endif

	const char *path = BUILD_DIR "/" LIBNAME;
	DllLib h = load_library(path);
	if (!h) {
		fprintf(stderr, "Could not load shared library at %s", path);
		exit(EXIT_FAILURE);
	}

	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wpedantic"
	p_grug_tests_run                         = (void (*)(const char*, const char*, struct grug_state_vtable, struct grug_tests_options))load_sym(h, "grug_tests_run");
	p_grug_tests_runtime_error_handler       = (void (*)(const char*, enum grug_runtime_error_type, const char*, const char*, const char*))load_sym(h, "grug_tests_runtime_error_handler");
	p_game_fn_nothing                        = (game_fn)load_sym(h, "game_fn_nothing");
	p_game_fn_magic                          = (game_fn)load_sym(h, "game_fn_magic");
	p_game_fn_d_double                       = (game_fn)load_sym(h, "game_fn_d_double");
	p_game_fn_d_magic                        = (game_fn)load_sym(h, "game_fn_d_magic");
	p_game_fn_initialize                     = (game_fn)load_sym(h, "game_fn_initialize");
	p_game_fn_initialize_bool                = (game_fn)load_sym(h, "game_fn_initialize_bool");
	p_game_fn_identity                       = (game_fn)load_sym(h, "game_fn_identity");
	p_game_fn_default                        = (game_fn)load_sym(h, "game_fn_default");
	p_reg_game_fn_default                    = (generic_fn_reg)load_sym(h, "reg_game_fn_default");
	p_reg_game_fn_specialized                = (generic_fn_reg)load_sym(h, "reg_game_fn_specialized");
	p_game_fn_max                            = (game_fn)load_sym(h, "game_fn_max");
	p_game_fn_say                            = (game_fn)load_sym(h, "game_fn_say");
	p_game_fn_show                           = (game_fn)load_sym(h, "game_fn_show");
	p_game_fn_sin                            = (game_fn)load_sym(h, "game_fn_sin");
	p_game_fn_cos                            = (game_fn)load_sym(h, "game_fn_cos");
	p_game_fn_mega                           = (game_fn)load_sym(h, "game_fn_mega");
	p_game_fn_eval_order_1                   = (game_fn)load_sym(h, "game_fn_eval_order_1");
	p_game_fn_eval_order_2                   = (game_fn)load_sym(h, "game_fn_eval_order_2");
	p_game_fn_get_false                      = (game_fn)load_sym(h, "game_fn_get_false");
	p_game_fn_set_is_happy                   = (game_fn)load_sym(h, "game_fn_set_is_happy");
	p_game_fn_draw                           = (game_fn)load_sym(h, "game_fn_draw");
	p_game_fn_utils                          = (game_fn)load_sym(h, "game_fn_utils");
	p_game_fn_assert_state_is_not_null       = (game_fn)load_sym(h, "game_fn_assert_state_is_not_null");
	p_game_fn_Utils_assert_state_is_not_null = (game_fn)load_sym(h, "game_fn_Utils_assert_state_is_not_null");
	p_game_fn_blocked_alrm                   = (game_fn)load_sym(h, "game_fn_blocked_alrm");
	p_game_fn_spawn                          = (game_fn)load_sym(h, "game_fn_spawn");
	p_game_fn_spawn_d                        = (game_fn)load_sym(h, "game_fn_spawn_d");
	p_game_fn_has_resource                   = (game_fn)load_sym(h, "game_fn_has_resource");
	p_game_fn_has_optional_resource          = (game_fn)load_sym(h, "game_fn_has_optional_resource");
	p_game_fn_has_entity                     = (game_fn)load_sym(h, "game_fn_has_entity");
	p_game_fn_has_string                     = (game_fn)load_sym(h, "game_fn_has_string");
	p_game_fn_get_opponent                   = (game_fn)load_sym(h, "game_fn_get_opponent");
	p_game_fn_get_os                         = (game_fn)load_sym(h, "game_fn_get_os");
	p_game_fn_set_d                          = (game_fn)load_sym(h, "game_fn_set_d");
	p_game_fn_set_opponent                   = (game_fn)load_sym(h, "game_fn_set_opponent");
	p_game_fn_motherload                     = (game_fn)load_sym(h, "game_fn_motherload");
	p_game_fn_motherload_subless             = (game_fn)load_sym(h, "game_fn_motherload_subless");
	p_game_fn_offset_32_bit_f32              = (game_fn)load_sym(h, "game_fn_offset_32_bit_f32");
	p_game_fn_offset_32_bit_i32              = (game_fn)load_sym(h, "game_fn_offset_32_bit_i32");
	p_game_fn_offset_32_bit_string           = (game_fn)load_sym(h, "game_fn_offset_32_bit_string");
	p_game_fn_talk                           = (game_fn)load_sym(h, "game_fn_talk");
	p_game_fn_get_position                   = (game_fn)load_sym(h, "game_fn_get_position");
	p_game_fn_set_position                   = (game_fn)load_sym(h, "game_fn_set_position");
	p_game_fn_cause_game_fn_error            = (game_fn)load_sym(h, "game_fn_cause_game_fn_error");
	p_game_fn_Utils_cause_game_fn_error      = (game_fn)load_sym(h, "game_fn_Utils_cause_game_fn_error");
	p_game_fn_Utils_fail                     = (game_fn)load_sym(h, "game_fn_Utils_fail");
	p_game_fn_call_on_b_fn                   = (game_fn)load_sym(h, "game_fn_call_on_b_fn");
	p_game_fn_call_on_b_fn_number            = (game_fn)load_sym(h, "game_fn_call_on_b_fn_number");
	p_game_fn_Utils_call_on_b_fn             = (game_fn)load_sym(h, "game_fn_Utils_call_on_b_fn");
	p_game_fn_print_csv                      = (game_fn)load_sym(h, "game_fn_print_csv");
	p_game_fn_box_number                     = (game_fn)load_sym(h, "game_fn_box_number");
	p_game_fn_vec_new                        = (game_fn)load_sym(h, "game_fn_vec_number_new");
	p_game_fn_vec_with_capacity              = (game_fn)load_sym(h, "game_fn_vec_number_with_capacity");
	p_game_fn_vec_push                       = (game_fn)load_sym(h, "game_fn_vec_number_push");
	p_game_fn_vec_pop                        = (game_fn)load_sym(h, "game_fn_vec_number_pop");
	p_game_fn_vec_insert                     = (game_fn)load_sym(h, "game_fn_vec_number_insert");

    p_game_fn_box                            = (game_fn)load_sym(h, "game_fn_box");
    p_game_fn_box_get                        = (game_fn)load_sym(h, "game_fn_box_get");
	
    p_game_fn_make_pair                      = (game_fn)load_sym(h, "game_fn_make_pair");
    p_game_fn_pair_first                     = (game_fn)load_sym(h, "game_fn_pair_first");
    p_game_fn_pair_second                    = (game_fn)load_sym(h, "game_fn_pair_second");
	#pragma GCC diagnostic pop
}

static char* parse_mod_api(const char* mod_api_path) {
	if (ends_with(mod_api_path, "err_mod_api.json")) {
		return "Error parsing mod_api";
	} else {
		return NULL;
	}
}

// The mode tests are the only ones whose expected calls differ between the
// two states, so the fake state remembers which one it is.
static struct grug_state* create_grug_state(const char* mod_api_path, const char* mods_dir, bool safe_mode) {
	(void)(mod_api_path);
	saved_mods_dir_path = mods_dir;
	if (mods_dir && streq(mods_dir, ".grug_tmp_resource_reloading")) {
		resource_reloading_update_count = 0;
		updated_resource_paths_count = 0;
	}
	return (struct grug_state*)(safe_mode ? &safe_state : &unsafe_state);
}

static void destroy_grug_state(struct grug_state* grug_state) {
	(void)grug_state;
}

int main(int argc, const char *argv[]) {
	load_tests_library();

	const char *whitelisted_test = NULL;
	const char *results_json_path = NULL;
	bool continue_on_fail = false;

	for (int i = 1; i < argc; i++) {
		if (streq(argv[i], "--continue-on-fail")) {
			continue_on_fail = true;
		} else if (streq(argv[i], "--results-json-path")) {
			if (i + 1 >= argc) {
				fprintf(stderr, "Error: --results-json-path requires a path argument\n");
				exit(EXIT_FAILURE);
			}
			results_json_path = argv[++i];
		} else if (whitelisted_test == NULL) {
			whitelisted_test = argv[i];
		} else {
			fprintf(stderr, "Usage: %s [test name] [--continue-on-fail] [--results-json-path <JSON path>]\n", argv[0]);
			exit(EXIT_FAILURE);
		}
	}

	p_grug_tests_run(
		"tests",
		"mod_api.json",
		(struct grug_state_vtable) {
			.parse_mod_api = parse_mod_api,
			.create_grug_state = create_grug_state,
			.destroy_grug_state = destroy_grug_state,
			.compile_grug_file = compile_grug_file,
			.destroy_grug_file = destroy_grug_file,
			.create_entity = create_entity,
			.destroy_entity = destroy_entity,
			.update = update,
			.get_updated_resources = get_updated_resources,
			.call_export_fn = call_export_fn,
			.grug_to_json = grug_to_json,
			.grug_to_grir = grug_to_grir,
			.json_to_grug = json_to_grug,
			.game_fn_error = game_fn_error,
		},
		(struct grug_tests_options) {
			.whitelisted_test = whitelisted_test,
			.continue_on_fail = continue_on_fail,
			.results_json_path = results_json_path,
		}
	);
}
