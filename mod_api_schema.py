import glob
import json
import os
import re
import sys
import tempfile
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence, Tuple, Union, cast

from jsonschema import Draft7Validator, ValidationError, validate
from json.decoder import JSONDecodeError

# Each case directory's name says which rule its err file must break. Without
# this, any rejection counted, so an err file with an unrelated typo kept the
# corpus green while proving nothing about the rule in its name.
Rule = Tuple[str, int]

# A suffix maps to the jsonschema keyword that must reject the file and to the
# number of errors it must raise. Order matters: `class_name_must_be_type_name`
# also ends in `_must_be_name`, so the more specific suffix has to come first.
SUFFIX_RULES: Tuple[Tuple[str, Rule], ...] = (
    ("_must_be_type_name", ("pattern", 1)),
    ("_must_be_export_name", ("pattern", 1)),
    ("_must_be_name", ("pattern", 1)),
    ("_must_not_end_with_a_newline", ("pattern", 1)),
    ("_must_be_present", ("required", 1)),
    ("_must_be_object", ("type", 1)),
    ("_must_be_array", ("type", 1)),
    ("_must_be_string", ("type", 1)),
    ("_must_be_boolean", ("type", 1)),
)

# A suffix cannot express these three names, so they are written out.
EXPLICIT_RULES: Dict[str, Rule] = {
    "grammar_name_boundaries": ("pattern", 1),
    "method_and_static_method_names_must_be_names": ("pattern", 2),
    "optional_only_on_resource_types": ("not", 1),
}

# The keyword and count say what failed; this table says where, because a case
# can otherwise pass by breaking the same keyword on an unrelated node. Each
# pattern is the error path the case is about, with `*` matching any class,
# method, entity or function name and any array index. Every case that goes
# through the schema needs an entry, so a new case has to say which node its
# error belongs to instead of accepting any node with the right keyword.
ERROR_PATHS: Dict[str, Tuple[Tuple[str, ...], ...]] = {
    "class_generic_name_must_be_string": (("classes", "*", "used_generics", "*", "name"),),
    "class_must_be_object": (("classes", "*"),),
    "class_name_must_be_type_name": (("classes",),),
    "class_static_methods_must_be_object": (("classes", "*", "static_methods"),),
    "classes_must_be_object": (("classes",),),
    "constraint_implementor_generic_constraint_must_be_string": (
        ("constraints", "*", "implementors", "*", "used_generics", "*", "constraints", "*"),
    ),
    "constraint_implementor_generic_constraints_must_be_array": (
        ("constraints", "*", "implementors", "*", "used_generics", "*", "constraints"),
    ),
    "constraint_implementor_generic_must_be_object": (
        ("constraints", "*", "implementors", "*", "used_generics", "*"),
    ),
    "constraint_implementor_must_be_object": (("constraints", "*", "implementors", "*"),),
    "constraint_implementor_used_generics_must_be_array": (
        ("constraints", "*", "implementors", "*", "used_generics"),
    ),
    "constraint_implementors_must_be_array": (("constraints", "*", "implementors"),),
    "constraint_must_be_object": (("constraints", "*"),),
    "constraints_must_be_object": (("constraints",),),
    "description_must_be_present": (("classes", "*"),),
    "description_must_be_string": (("classes", "*", "description"),),
    "entities_must_be_object": (("entities",),),
    "entity_methods_must_be_object": (("entities", "*", "methods"),),
    "entity_must_be_object": (("entities", "*"),),
    "entity_name_must_be_type_name": (("entities",),),
    "entity_static_method_must_be_object": (("entities", "*", "static_methods", "*"),),
    "entity_static_methods_must_be_object": (("entities", "*", "static_methods"),),
    "export_fn_must_be_object": (("entities", "*", "export_functions", "*"),),
    "export_function_name_must_be_export_name": (
        ("entities", "*", "export_functions", "*", "name"),
    ),
    "export_functions_must_be_array": (("entities", "*", "export_functions"),),
    "generic_constraint_must_be_string": (
        ("host_functions", "*", "used_generics", "*", "constraints", "*"),
    ),
    "generic_constraints_must_be_array": (
        ("host_functions", "*", "used_generics", "*", "constraints"),
    ),
    "generic_must_be_object": (("host_functions", "*", "used_generics", "*"),),
    "grammar_name_boundaries": (("classes",),),
    "host_fn_generic_name_must_be_string": (
        ("host_functions", "*", "used_generics", "*", "name"),
    ),
    "host_fn_must_be_object": (("host_functions", "*"),),
    "host_fn_parameters_must_be_array": (("host_functions", "*", "parameters"),),
    "host_fn_used_generics_must_be_array": (("host_functions", "*", "used_generics"),),
    "host_function_name_must_be_name": (("host_functions",),),
    "host_functions_must_be_object": (("host_functions",),),
    "method_and_static_method_names_must_be_names": (
        ("classes", "*", "methods"),
        ("classes", "*", "static_methods"),
    ),
    "method_must_be_object": (("classes", "*", "methods", "*"),),
    "methods_must_be_object": (("classes", "*", "methods"),),
    "name_must_not_end_with_a_newline": (("host_functions",),),
    "optional_only_on_resource_types": (("host_functions", "*", "parameters", "*", "type"),),
    "parameter_must_be_object": (("host_functions", "*", "parameters", "*"),),
    "parameter_type_must_be_object": (("host_functions", "*", "parameters", "*", "type"),),
    "parameter_type_must_be_present": (("host_functions", "*", "parameters", "*"),),
    "root_must_be_object": ((),),
    "static_method_description_must_be_present": (
        ("classes", "*", "static_methods", "*"),
    ),
    "static_method_must_be_object": (("classes", "*", "static_methods", "*"),),
    "type_generics_must_be_array": (("host_functions", "*", "return_type", "generics"),),
    "type_optional_must_be_boolean": (
        ("host_functions", "*", "parameters", "*", "type", "optional"),
    ),
}

# This case is not valid JSON at all, so no jsonschema keyword is expected.
JSON_DECODE_CASE = "mod_api_must_be_valid_json"

# jsonschema reports a missing property as "'name' is a required property".
REQUIRED_PROPERTY = re.compile(r"'([^']+)' is a required property")

PathPart = Union[str, int]
JsonPath = List[PathPart]


def load_json(path: str):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def expected_rule(case_name: str) -> Optional[Rule]:
    """Return the keyword and error count the case must produce.

    None means the case must fail to parse as JSON.
    """
    if case_name == JSON_DECODE_CASE:
        return None
    if case_name in EXPLICIT_RULES:
        return EXPLICIT_RULES[case_name]
    for suffix, rule in SUFFIX_RULES:
        if case_name.endswith(suffix):
            return rule
    raise ValueError(
        f"{case_name} names no rule: add it to EXPLICIT_RULES or give it a suffix in SUFFIX_RULES"
    )


def format_path(path: Sequence[PathPart]) -> str:
    if not path:
        return "<root>"
    return "/".join(str(part) for part in path)


def format_rule(rule: Rule) -> str:
    keyword, count = rule
    noun = "error" if count == 1 else "errors"
    return f"{count} {keyword} {noun}"


def format_errors(errors: Sequence[ValidationError]) -> str:
    return "; ".join(
        f"{error.validator} at {format_path(list(error.absolute_path))}: {error.message}"
        for error in errors
    )


def format_differences(differences: Sequence[JsonPath]) -> str:
    return "differs at: " + ", ".join(format_path(difference) for difference in differences)


def json_kind(value: Any) -> str:
    """Name the JSON kind of a loaded value, so a type change counts as a diff."""
    if value is None:
        return "null"
    if isinstance(value, bool):
        return "boolean"
    if isinstance(value, int):
        return "integer"
    if isinstance(value, float):
        return "float"
    if isinstance(value, str):
        return "string"
    if isinstance(value, list):
        return "array"
    return "object"


def collect_subtree_paths(value: object, path: JsonPath, differences: List[JsonPath]) -> None:
    """Record a subtree that exists on only one side, down to its leaves."""
    differences.append(path)
    if isinstance(value, dict):
        value_dict = cast(Dict[str, Any], value)
        for key in sorted(value_dict.keys()):
            collect_subtree_paths(value_dict[key], path + [key], differences)
    elif isinstance(value, list):
        value_list = cast(List[Any], value)
        for index, item in enumerate(value_list):
            collect_subtree_paths(item, path + [index], differences)


def collect_differences(
    ok_value: object,
    err_value: object,
    path: JsonPath,
    differences: List[JsonPath],
    one_sided: List[JsonPath],
) -> None:
    """Record every path at which the two loaded trees differ.

    A changed value, a changed type and a missing or added key all count. A
    subtree that exists on only one side has no counterpart to compare its
    children against, so it is recorded down to its leaves and its container is
    remembered in `one_sided`.
    """
    if isinstance(ok_value, dict) and isinstance(err_value, dict):
        ok_dict = cast(Dict[str, Any], ok_value)
        err_dict = cast(Dict[str, Any], err_value)
        for key in sorted(set(ok_dict.keys()) | set(err_dict.keys())):
            if key not in ok_dict or key not in err_dict:
                container = path + [key]
                one_sided.append(container)
                subtree = err_dict[key] if key in err_dict else ok_dict[key]
                collect_subtree_paths(subtree, container, differences)
            else:
                collect_differences(
                    ok_dict[key], err_dict[key], path + [key], differences, one_sided
                )
    elif isinstance(ok_value, list) and isinstance(err_value, list):
        ok_list = cast(List[Any], ok_value)
        err_list = cast(List[Any], err_value)
        for index in range(max(len(ok_list), len(err_list))):
            if index >= len(ok_list) or index >= len(err_list):
                container = path + [index]
                one_sided.append(container)
                subtree = err_list[index] if index < len(err_list) else ok_list[index]
                collect_subtree_paths(subtree, container, differences)
            else:
                collect_differences(
                    ok_list[index], err_list[index], path + [index], differences, one_sided
                )
    elif json_kind(ok_value) != json_kind(err_value) or ok_value != err_value:
        differences.append(path)


def is_prefix(prefix: Sequence[PathPart], path: Sequence[PathPart]) -> bool:
    return len(prefix) <= len(path) and list(path[: len(prefix)]) == list(prefix)


def path_matches(path: Sequence[PathPart], pattern: Sequence[str]) -> bool:
    """Say whether `path` is the location `pattern` names; `*` matches any part."""
    if len(path) != len(pattern):
        return False
    return all(
        expected == "*" or expected == part for part, expected in zip(path, pattern)
    )


def paths_match_expected(
    paths: Sequence[JsonPath], patterns: Sequence[Tuple[str, ...]]
) -> bool:
    """Say whether the errors are exactly the locations the case expects.

    Each error takes one pattern and no pattern serves two errors, so a case
    that names two nodes cannot pass by breaking one of them twice.
    """
    if len(paths) != len(patterns):
        return False
    used = [False] * len(patterns)

    def assign(index: int) -> bool:
        if index == len(paths):
            return True
        for pattern_index, pattern in enumerate(patterns):
            if not used[pattern_index] and path_matches(paths[index], pattern):
                used[pattern_index] = True
                if assign(index + 1):
                    return True
                used[pattern_index] = False
        return False

    return assign(0)


def difference_is_covered(
    difference: JsonPath,
    error_paths: Sequence[JsonPath],
    one_sided: Sequence[JsonPath],
) -> bool:
    """Say whether an error explains a difference.

    An error at or above the difference explains it. A subtree that exists on
    only one side has nothing to compare against, so an error anywhere inside
    that subtree explains the whole subtree, its container included.
    """
    if any(is_prefix(error_path, difference) for error_path in error_paths):
        return True
    for container in one_sided:
        if is_prefix(container, difference) and any(
            is_prefix(container, error_path) for error_path in error_paths
        ):
            return True
    return False


def required_property(error: ValidationError) -> Optional[str]:
    """Return the property a `required` error names, from its message."""
    match = REQUIRED_PROPERTY.search(error.message)
    if match is None:
        return None
    return match.group(1)


class CaseOutcome:
    """What checking one case printed, and what it found wrong."""

    def __init__(self) -> None:
        self.messages: List[str] = []
        self.failures: List[str] = []


def check_case(case_dir: Path, schema: Dict[str, Any]) -> CaseOutcome:
    """Check that one case fails on the rule its directory names."""
    outcome = CaseOutcome()
    case_name = case_dir.name
    err_file = case_dir / "err_mod_api.json"
    ok_file = case_dir / "ok_mod_api.json"

    try:
        rule = expected_rule(case_name)
    except ValueError as error:
        outcome.failures.append(str(error))
        return outcome

    try:
        err_text = err_file.read_text(encoding="utf-8")
    except OSError as error:
        outcome.failures.append(f"{case_name}: could not read err_mod_api.json: {error}")
        return outcome

    if rule is None:
        try:
            json.loads(err_text)
        except JSONDecodeError as error:
            outcome.messages.append(f"{err_file} correctly failed to parse")
            outcome.messages.append(f"  {error}")
            return outcome
        outcome.failures.append(
            f"{case_name}: should have failed to parse as JSON, but it parsed"
        )
        return outcome

    try:
        err_data = json.loads(err_text)
    except JSONDecodeError as error:
        outcome.failures.append(
            f"{case_name}: should have failed on {format_rule(rule)}, "
            f"but the file is not valid JSON: {error}"
        )
        return outcome

    # Typed as Any because jsonschema's `iter_errors` overload leaves the
    # element type partially unknown when the instance is plain JSON.
    validator: Any = Draft7Validator(schema)
    errors = sorted(
        validator.iter_errors(err_data),
        key=lambda error: "/".join(str(part) for part in error.absolute_path),
    )
    if not errors:
        outcome.failures.append(
            f"{case_name}: should have failed on {format_rule(rule)}, but it passed validation"
        )
        return outcome

    expected_keyword, expected_count = rule
    if len(errors) != expected_count or any(
        error.validator != expected_keyword for error in errors
    ):
        outcome.failures.append(
            f"{case_name}: should have failed on {format_rule(rule)}, "
            f"but raised {len(errors)} error(s): {format_errors(errors)}"
        )
        return outcome

    # The ok file is the reference the err file is measured against, for the
    # error's location as much as for the edits around it.
    try:
        ok_data = json.loads(ok_file.read_text(encoding="utf-8"))
    except (OSError, JSONDecodeError) as error:
        outcome.failures.append(
            f"{case_name}: could not read ok_mod_api.json to check where the err file differs: {error}"
        )
        return outcome

    # A case names one rule on one node, so the error has to be at that node.
    # Without this, a class that stays a class passes `class_must_be_object` by
    # making some other object a string, or `class_name_must_be_type_name` by
    # adding a subtree whose own name is invalid.
    error_paths = [list(error.absolute_path) for error in errors]
    expected_paths = ERROR_PATHS.get(case_name)
    if expected_paths is None:
        outcome.failures.append(
            f"{case_name}: has no entry in ERROR_PATHS, so nothing checks which node its "
            "error must be at"
        )
        return outcome
    if not paths_match_expected(error_paths, expected_paths):
        outcome.failures.append(
            f"{case_name}: the errors are at "
            f"{', '.join(format_path(path) for path in error_paths)}, but this case expects "
            f"{', '.join('/'.join(pattern) or '<root>' for pattern in expected_paths)}"
        )
        return outcome

    # jsonschema reports a `required` error at the containing object, so the
    # case name has to say which sibling is missing. Otherwise any missing
    # property under that object would satisfy a `_must_be_present` case.
    if expected_keyword == "required":
        case_words = set(case_name.split("_"))
        for error in errors:
            property_name = required_property(error)
            if property_name is None or property_name not in cast(
                Sequence[str], error.validator_value
            ):
                outcome.failures.append(
                    f"{case_name}: could not read which property the required error at "
                    f"{format_path(list(error.absolute_path))} is about: {error.message}"
                )
                return outcome
            if property_name not in case_words:
                outcome.failures.append(
                    f"{case_name}: the required error at "
                    f"{format_path(list(error.absolute_path))} names property "
                    f"{property_name!r}, which is not one of the case name's words: "
                    f"{', '.join(sorted(case_words))}"
                )
                return outcome

    # Every edit the err file carries must be explained by an error, so an err
    # file that collects an unrelated change does not pass on the strength of
    # its one intended failure.
    differences: List[JsonPath] = []
    one_sided: List[JsonPath] = []
    collect_differences(ok_data, err_data, [], differences, one_sided)
    if not differences:
        outcome.failures.append(
            f"{case_name}: err_mod_api.json is identical to ok_mod_api.json"
        )
        return outcome

    for difference in differences:
        if not difference_is_covered(difference, error_paths, one_sided):
            outcome.failures.append(
                f"{case_name}: the err file differs at {format_path(difference)}, but no "
                f"error is at or above it (errors: "
                f"{', '.join(format_path(path) for path in error_paths)}; "
                f"{format_differences(differences)})"
            )
            return outcome

    for error in errors:
        outcome.messages.append(f"{err_file} correctly failed schema validation.")
        outcome.messages.append(f"  {error.message}")
    return outcome


def self_check(schema: Dict[str, Any]) -> None:
    """Prove check_case rejects six cases that would otherwise pass.

    The first arm's err file fails `required` while its name promises `pattern`.
    The second is `parameter_type_must_be_present` with the wrong property
    missing, which only the required-property check rejects. The third adds an
    entity with a bad method name to a valid file, so the only error is at a
    node the case does not name. The fourth removes a class's description from
    a case about a static method's. The fifth carries the intended required
    error plus an unrelated description edit, which only the pair-difference
    check rejects. The sixth makes a class's description a number in a case
    about the class's own type. The temporary tree lives under tempfile, so
    nothing in the repository changes.
    """
    arms: Tuple[Tuple[str, Dict[str, Any], Dict[str, Any], Tuple[str, ...]], ...] = (
        (
            "class_name_must_be_type_name",
            {"classes": {"Test": {"description": "Foo"}}},
            {"classes": {"Test": {}}},
            ("pattern", "required"),
        ),
        (
            "parameter_type_must_be_present",
            {
                "host_functions": {
                    "test": {
                        "description": "Foo",
                        "parameters": [
                            {"name": "input", "type": {"name": "string"}}
                        ],
                    }
                }
            },
            {
                "host_functions": {
                    "test": {
                        "description": "Foo",
                        "parameters": [{"type": {"name": "string"}}],
                    }
                }
            },
            ("required", "'name'", "type"),
        ),
        (
            "class_name_must_be_type_name",
            {"classes": {"Math": {"description": "Foo"}}},
            {
                "classes": {"Math": {"description": "Foo"}},
                "entities": {
                    "E": {
                        "description": "Foo",
                        "methods": {"Bad2": {"description": "Foo"}},
                    }
                },
            },
            ("entities/E/methods", "expects classes"),
        ),
        (
            "static_method_description_must_be_present",
            {
                "classes": {
                    "Test": {
                        "description": "Foo",
                        "static_methods": {"new": {"description": "Foo"}},
                    }
                }
            },
            {
                "classes": {
                    "Test": {
                        "static_methods": {"new": {"description": "Foo"}},
                    }
                }
            },
            ("classes/Test", "static_methods"),
        ),
        (
            "parameter_type_must_be_present",
            {
                "host_functions": {
                    "test": {
                        "description": "Foo",
                        "parameters": [
                            {"name": "input", "type": {"name": "string"}}
                        ],
                    }
                }
            },
            {
                "host_functions": {
                    "test": {
                        "description": "Bar",
                        "parameters": [{"name": "input"}],
                    }
                }
            },
            ("differs at", "host_functions/test/description"),
        ),
        (
            "class_must_be_object",
            {"classes": {"Test": {"description": "Foo"}}},
            {"classes": {"Test": {"description": 42}}},
            ("classes/Test/description", "expects classes/*"),
        ),
    )

    for case_name, ok_data, err_data, reasons in arms:
        with tempfile.TemporaryDirectory(prefix="grug-tests-schema-self-check-") as tmp_dir:
            case_dir = Path(tmp_dir) / case_name
            case_dir.mkdir()
            (case_dir / "ok_mod_api.json").write_text(
                json.dumps(ok_data), encoding="utf-8"
            )
            (case_dir / "err_mod_api.json").write_text(
                json.dumps(err_data), encoding="utf-8"
            )
            outcome = check_case(case_dir, schema)

        if not outcome.failures:
            print(f"FAIL: the self-check passed the mislabeled `{case_name}` case.")
            sys.exit(1)
        if not any(
            all(reason in failure for reason in reasons) for failure in outcome.failures
        ):
            print(f"FAIL: the self-check rejected `{case_name}` for the wrong reason.")
            for failure in outcome.failures:
                print(f"  {failure}")
            sys.exit(1)
        print(f"SUCCESS: the self-check rejected `{case_name}` for the expected reason.")


def main():
    if not os.path.exists("mod_api_schema.json"):
        print("Error: mod_api_schema.json not found.")
        sys.exit(1)

    schema = load_json("mod_api_schema.json")

    # The case check is what keeps the corpus honest, so it is proved on every
    # invocation before any case is trusted.
    self_check(schema)

    # Each case directory is one rule, with a file that must pass and one that must fail.
    # The two globs below find whichever side exists, so without this check a directory
    # that lost one side would quietly keep testing only the other.
    for case_dir in sorted(p for p in Path("tests/mod_api_schema").iterdir() if p.is_dir()):
        for name in ("ok_mod_api.json", "err_mod_api.json"):
            if not (case_dir / name).is_file():
                print(f"FAIL: {case_dir} is missing {name}.")
                sys.exit(1)

    # Validate the root mod_api.json
    try:
        valid_data = load_json("mod_api.json")
        validate(instance=valid_data, schema=schema)
        print("SUCCESS: mod_api.json passed schema validation.")
    except ValidationError as e:
        print(f"FAIL: mod_api.json failed schema validation.\nError: {e.message} at {e.path}")
        sys.exit(1)
    except FileNotFoundError:
        print("Warning: mod_api.json not found, skipping valid file check.")

    # Validate that files in tests/err_mod_api/ intentionally FAIL on the rule
    # the case directory is named after.
    err_files = glob.glob("tests/mod_api_schema/*/err_mod_api.json")
    for err_file in err_files:
        outcome = check_case(Path(err_file).parent, schema)
        for message in outcome.messages:
            print(message)
        for failure in outcome.failures:
            print(f"FAIL: {failure}")
        if outcome.failures:
            sys.exit(1)

    ok_files = glob.glob("tests/mod_api_schema/*/ok_mod_api.json")
    for ok_file in ok_files:
        try:
            ok_data = load_json(ok_file)
            validate(instance=ok_data, schema=schema)
            # If we reach here, the file passed when it shouldn't have
            print(f"SUCCESS: {ok_file} passed validation")
        except ValidationError as e:
            print(f"FAIL: {ok_file} failed validation, but it should have passed.")
            print(f"  {e.message}")
            sys.exit(1)
        except Exception as e:
            print(f"Error reading {ok_file}: {e}")
            sys.exit(1)

    semantic_err_files = glob.glob("tests/mod_api_semantics/*/*.json")
    for semantic_err_file in semantic_err_files:
        try:
            semantic_err_data = load_json(semantic_err_file)
            validate(instance=semantic_err_data, schema=schema)
            print(f"SUCCESS: {semantic_err_file} passed validation")
        except ValidationError as e:
            print(f"FAIL: {semantic_err_file} failed validation, but it should have passed.")
            print(f"  {e.message}")
            sys.exit(1)
        except Exception as e:
            print(f"Error reading {semantic_err_file}: {e}")
            sys.exit(1)


if __name__ == "__main__":
    main()
