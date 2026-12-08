#pragma once

#define _XOPEN_SOURCE 700 // This is required to get struct FTW from ftw.h

#include <stdbool.h> // Provides bool
#include <stddef.h> // Provides size_t
#include <stdint.h> // Provides uint32_t
#include <stdlib.h> // for ealloc
#include <assert.h>  

#ifndef GRUG_TYPE_NUMBER
	#define GRUG_TYPE_NUMBER double
#endif
#ifndef GRUG_TYPE_BOOL
	#define GRUG_TYPE_BOOL bool
#endif
#ifndef GRUG_TYPE_STRING
	#define GRUG_TYPE_STRING const char*
#endif
#ifndef GRUG_TYPE_ID
	#define GRUG_TYPE_ID uint64_t
#endif

#ifndef GRUG_TYPE_ON_FN_ID
	#define GRUG_TYPE_ON_FN_ID uint64_t
#endif

union grug_value {
#ifndef GRUG_NO_NUMBER
	GRUG_TYPE_NUMBER _number;
#endif
#ifndef GRUG_NO_BOOL
	GRUG_TYPE_BOOL _bool;
#endif
#ifndef GRUG_NO_STRING
	GRUG_TYPE_STRING _string;
#endif
#ifndef GRUG_NO_ID
	GRUG_TYPE_ID _id;
#endif
};

// Forward declarations to opaque ids
struct grug_state;
struct grug_file_id;
struct grug_entity_id;

enum grug_type_enum {
	GRUG_TYPE_ENUM_VOID,
	GRUG_TYPE_ENUM_BOOL,
	GRUG_TYPE_ENUM_NUMBER,
	GRUG_TYPE_ENUM_STRING,
	GRUG_TYPE_ENUM_ID,
	GRUG_TYPE_ENUM_RESOURCE,
	GRUG_TYPE_ENUM_ENTITY
};

struct grug_type {
	uint32_t type;
	union {
		struct {
			char* name;
			struct grug_type* generics;
			size_t generics_len;
		} id;
		char* resource_extension;
		char* entity_type;
	} data;
};

#define CALL_GENERIC(state, game_fn_name, generics, ...) p_game_fn_##game_fn_name((state), (const union grug_value[]){ __VA_ARGS__ }, generics)
#define CALL_ARGLESS_GENERIC(state, game_fn_name, generics) p_game_fn_##game_fn_name((state), NULL, generics)

#define CALL(state, game_fn_name, ...) p_game_fn_##game_fn_name((state), (const union grug_value[]){ __VA_ARGS__ }, NULL)

#define CALL_ARGLESS(state, game_fn_name) p_game_fn_##game_fn_name((state), NULL, NULL)

typedef union grug_value (*game_fn)(struct grug_state* state, const union grug_value[], const struct grug_type[]);
typedef game_fn (*generic_fn_reg)(struct grug_type* types);

static inline union grug_value grug_number(GRUG_TYPE_NUMBER v) { union grug_value r; r._number = v; return r; }
static inline union grug_value grug_bool(GRUG_TYPE_BOOL v) { union grug_value r; r._bool = v; return r; }
static inline union grug_value grug_string(GRUG_TYPE_STRING v) { union grug_value r; r._string = v; return r; }
static inline union grug_value grug_id(GRUG_TYPE_ID v) { union grug_value r; r._id = v; return r; }
static inline union grug_value grug_void(void) { union grug_value r = {0}; return r; }

enum grug_runtime_error_type {
	GRUG_ON_FN_STACK_OVERFLOW,
	GRUG_ON_FN_TIME_LIMIT_EXCEEDED,
	GRUG_ON_FN_GAME_FN_ERROR,
};

/**
 * @typedef create_grug_state_t
 * @brief Create an instance of `grug_state` that can be passed to all other functions.
 *
 * @param mod_api_path Path to the mod_api.json this state will be initialized with.
 * @param mods_dir Path to the mods directory this state should use.
 * @param safe_mode Whether the mods are run in safe mode, where runtime errors must be thrown.
 *        Unsafe mode skips the time limit, the recursion limit and the unwinding of a host
 *        function error, and nothing else: a host function error is still reported to the runtime
 *        error handler in unsafe mode. tests/mode/ holds the tests that differ between the two.
 * @return NULL if an error occurred. If no state is needed, return a dummy value like 42.
 */
typedef struct grug_state* (*create_grug_state_t) (
	const char* mod_api_path,
	const char* mods_dir,
	bool safe_mode
);

/**
 * @typedef parse_mod_api_t
 * @brief Check if the input file path constitutes a valid mod_api.
 *
 * @param mod_api_path The path to the mod_api file.
 * @return NULL if no error was encountered, or a temporary error string if there was an error.
 */
typedef char* (*parse_mod_api_t)(const char* mod_api_path);

/**
 * @typedef destroy_grug_state_t
 * @brief Destroy a `state` that was created from a previous call to `create_grug_state`.
 *
 * @param grug_state The state to destroy.
 */
typedef void (*destroy_grug_state_t)(struct grug_state* state);

/**
 * @typedef compile_grug_file_t
 * @brief Function pointer type for compiling a grug file.
 *
 * @param state Current active grug state.
 * @param grug_file_path Path to the grug source file to compile.
 * @param error_out Out parameter for a compile error message. Outputs `NULL` on success.
 * @return An opaque identifier to the compiled file that can be used to create entities.
 */
typedef struct grug_file_id* (*compile_grug_file_t)(struct grug_state* state, const char* file_path, const char** error_out);

/**
 * @typedef destroy_grug_file_t
 * @brief Destroy a `file` that was created from a previous call to `compile_grug_file`.
 *
 * @param state Current active grug state.
 * @param file The grug file to destroy.
 */
typedef void (*destroy_grug_file_t)(struct grug_state* state, struct grug_file_id* file);

/**
 * @typedef create_entity_t
 * @brief Function pointer type for initializing a grug_entity and keeping it
 * ready for subsequent calls to call_export_fn_t.
 *
 * It should create an entity from the file id, initialize its globals, and
 * store the entity in a global.
 *
 * @param state Current active grug state.
 * @param file The file to create an entity and initialize globals for.
 * @param error_out Out parameter for a compile error message. Outputs `NULL` on success.
 * @return An opaque identifier to the created entity.
 */
typedef struct grug_entity_id* (*create_entity_t)(struct grug_state* state, struct grug_file_id* file, const char** error_out);

/**
 * @typedef destroy_entity_t
 * @brief Destroy an `entity` that was created from a previous call to `create_entity`.
 *
 * @param state Current active grug state.
 * @param entity The entity to destroy.
 */
typedef void (*destroy_entity_t)(struct grug_state* state, struct grug_entity_id* entity);

/**
 * @typedef update_t
 * @brief Function pointer type for recompiling all modified grug files.
 *
 * @param state Current active grug state.
 * @param error_out Out parameter for a compile error message. Outputs `NULL` on success.
 */
typedef void (*update_t)(struct grug_state* state, const char** error_out);

/**
 * @typedef get_updated_resources_t
 * @brief Function pointer type for retrieving the paths of every non-`.grug`
 * file within the mods directory that changed since the previous call to
 * `update_t`.
 *
 * Unlike `.grug` scripts, grug does not recompile or reload whatever lives
 * at these paths itself; the host is expected to do so (e.g. by reloading a
 * texture, a `.lang` file, or some JSON data). A path is reported here
 * regardless of whether any `.grug` script actually refers to it with a
 * `resource` string.
 *
 * @param state Current active grug state.
 * @param count_out Out parameter for the number of updated resource paths.
 * @return Array of `*count_out` paths, relative to the mods directory. Only
 * valid until the next call to `update_t`. May be `NULL` if `*count_out` is 0.
 */
typedef const char* const* (*get_updated_resources_t)(struct grug_state* state, size_t* count_out);

/**
 * @typedef call_export_fn_t
 * @brief Function pointer type for invoking a grug function handler.
 *
 * It should call `fn_name` on the entity created by `create_entity_t`
 * passing `args` and `args_count`.
 *
 * @param state Current active grug state.
 * @param file The file of the current entity. Must be the same as the
 * last call to `create_entity_t`.
 * @param fn_name Name of the grug function to invoke.
 * @param args Array of `grug_value` arguments to pass to the function.
 * @param args_count number of arguments being passed to the function.
 */
typedef void (*call_export_fn_t)(struct grug_state* state, struct grug_entity_id* entity, const char* fn_name, const union grug_value* args, size_t args_count);

/**
 * @typedef grug_to_json_t
 * @brief Function pointer type for converting a grug source buffer to JSON.
 *
 * It should parse the grug source contained in `input_grug_buffer`, produce a 
 * JSON representation of its AST, and write it to `output_json_buffer`. 
 * The output must be null-terminated.
 *
 * @param state Current active grug state.
 * @param input_grug_buffer Buffer containing the input grug source.
 * @param output_json_buffer Buffer to write the output JSON into.
 * @param output_buffer_len Size of the output buffer currently allocated.
 * @return true if there was an error while converting to JSON, false otherwise.
 */
typedef bool (*grug_to_json_t)(struct grug_state* state, const char *input_grug_buffer, char *output_json_buffer, size_t output_buffer_len);

/**
 * @typedef grug_to_grir_t
 * @brief Function pointer type for converting a grug source buffer to the
 * canonical typed text IR.
 *
 * It should parse and type-check the grug source contained in
 * `input_grug_buffer`, produce the canonical text IR of the typed AST, and
 * write it to `output_grir_buffer`. The output must be null-terminated.
 *
 * @param state Current active grug state.
 * @param file_path Path of the file relative to the mods directory, as it was
 * passed to `compile_grug_file_t`. The file name names the entity type whose
 * on functions the file is checked against.
 * @param input_grug_buffer Buffer containing the input grug source.
 * @param output_grir_buffer Buffer to write the output IR into.
 * @param output_buffer_len Size of the output buffer currently allocated.
 * @return true if there was an error while converting to IR, false otherwise.
 */
typedef bool (*grug_to_grir_t)(struct grug_state* state, const char *file_path, const char *input_grug_buffer, char *output_grir_buffer, size_t output_buffer_len);

/**
 * @typedef json_to_grug_t
 * @brief Function pointer type for converting a JSON source buffer to grug.
 *
 * It should parse the AST JSON from `input_json_buffer`, generate the 
 * equivalent textual grug source, and write it to `output_grug_buffer`.
 * The output must be null-terminated.
 *
 * @param state Current active grug state.
 * @param input_json_buffer Buffer containing the input JSON source.
 * @param output_grug_buffer Buffer to write the output grug source into.
 * @param output_buffer_len Size of the output buffer currently allocated.
 * @return true if there was an error while converting to grug, false otherwise.
 */
typedef bool (*json_to_grug_t)(struct grug_state* state, const char *input_json_buffer, char *output_grug_buffer, size_t output_buffer_len);

/**
 * @typedef game_fn_error_t
 * @brief Function pointer type for throwing a game function error.
 *
 * @param state Current active grug state.
 * @param message The error message.
 */
typedef void (*game_fn_error_t)(struct grug_state* state, const char *message);

/// A vtable of pointers passed from the grug implementation to grug-tests.
/// Contains all the functions needed to run the entire test suite.
struct grug_state_vtable {
	parse_mod_api_t parse_mod_api;
	create_grug_state_t create_grug_state;
	destroy_grug_state_t destroy_grug_state;
	compile_grug_file_t compile_grug_file;
	destroy_grug_file_t destroy_grug_file;
	create_entity_t create_entity;
	destroy_entity_t destroy_entity;
	update_t update;
	get_updated_resources_t get_updated_resources;
	call_export_fn_t call_export_fn;
	grug_to_json_t grug_to_json;
	grug_to_grir_t grug_to_grir;
	json_to_grug_t json_to_grug;
	game_fn_error_t game_fn_error;
};

/// Options controlling how grug_tests_run() behaves.
struct grug_tests_options {
	/// A specific test name to run. Pass NULL if all tests should be run.
	const char *whitelisted_test;

	/// By default, grug-tests stops immediately at the first failing test,
	/// just like it always has. Set this to true (--continue-on-fail on the
	/// command line) to keep running the remaining tests instead, so a
	/// single run can report every failure at once.
	bool continue_on_fail;

	/// Path of the JSON file that the results are written to. Pass NULL to
	/// use the default of "results.json" in the current working directory.
	const char *results_json_path;
};

/**
 * @brief Runs all grug tests.
 *
 * Called by the bindings to execute all available grug tests.
 * This function iterates over all `.grug` files in the following directories:
 * - `tests/err/`
 * - `tests/err_runtime/`
 * - `tests/ok/`
 *
 * On completion (or, with `options.continue_on_fail` set, after every test
 * has had a chance to run), the results of every test are written as JSON
 * to `options.results_json_path` (or "results.json" by default), and a
 * "Tests passed: X% (Y/Z)" summary is printed as the very last line of
 * output.
 *
 * @param tests_dir_path Path to grug-tests its tests/ directory.
 * @param mod_api_path Path to the mod_api.json in the root of grug-tests.
 * @param state_vtable vtable of the implementation's function pointers.
 * @param options Options controlling which test(s) to run, continue-on-fail
 * behavior, and the results.json path.
 */
void grug_tests_run(const char *tests_dir_path,
					const char *mod_api_path,
					struct grug_state_vtable state_vtable,
					struct grug_tests_options options);

/**
 * @brief Handles runtime errors during grug test execution.
 *
 * Called by the bindings whenever a runtime error occurs,  
 * allowing `tests.c` to verify that an expected runtime error took place.
 *
 * @param reason Human-readable description of the error.
 * @param type Type of runtime error.
 * @param on_fn_name Name of the function where the error occurred.
 * @param on_fn_path Path to the grug source file containing the function.
 * @param error_string The whole text the implementation prints for this
 *        error, or NULL if the implementation cannot produce one. It is
 *        compared with the test's `expected_error.txt`, so an
 *        implementation that passes NULL skips that comparison.
 */
void grug_tests_runtime_error_handler(const char *reason,
									  enum grug_runtime_error_type type,
									  const char *on_fn_name,
									  const char *on_fn_path,
									  const char *error_string);


/**
 * @brief Game functions that the bindings must call.
 */
union grug_value game_fn_nothing                           (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_magic                             (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_d_double                          (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_d_magic                           (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_initialize                        (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_initialize_bool                   (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_identity                          (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_max                               (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_say                               (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_show                              (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_sin                               (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_cos                               (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_count_matching                    (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_mega                              (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_eval_order_1                      (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_eval_order_2                      (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_get_false                         (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_set_is_happy                      (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_draw                              (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_utils                             (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_assert_state_is_not_null          (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_Utils_assert_state_is_not_null    (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_blocked_alrm                      (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_spawn                             (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_spawn_d                           (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_has_resource                      (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_has_optional_resource             (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_has_entity                        (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_has_string                        (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_get_opponent                      (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_get_os                            (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_set_d                             (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_set_opponent                      (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_motherload                        (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_motherload_subless                (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_offset_32_bit_f32                 (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_offset_32_bit_i32                 (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_offset_32_bit_string              (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_talk                              (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_get_position                      (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_set_position                      (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_cause_game_fn_error               (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_Utils_cause_game_fn_error         (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_Utils_fail                        (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_call_on_b_fn                      (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_call_on_b_fn_number               (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_Utils_call_on_b_fn                (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_print_csv                         (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_box_number                        (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);

union grug_value game_fn_vec_number_new                    (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_vec_number_with_capacity          (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_vec_number_push                   (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_vec_number_pop                    (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_vec_number_insert                 (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);

union grug_value game_fn_box                               (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_box_get                           (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);

union grug_value game_fn_default(struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
game_fn reg_game_fn_default(struct grug_type* types);
game_fn reg_game_fn_specialized(struct grug_type* types);

union grug_value game_fn_dict                              (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_dict_from_vec                     (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_dict_put                          (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);

union grug_value game_fn_make_pair                         (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
union grug_value game_fn_pair_first                        (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);

union grug_value game_fn_pair_second                       (struct grug_state* grug_state, const union grug_value args[], const struct grug_type generics[]);
