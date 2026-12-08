import json
import os
import sys
import tempfile
from pathlib import Path
from typing import Any, Dict, List, Sequence, Union

from jsonschema import Draft7Validator, ValidationError
from json.decoder import JSONDecodeError

# Each case is a directory whose name says the rule its err file must break.
# `expected_error.txt` holds the exact errors, one `path: message` line each,
# so a file that fails on a different rule, or at a different node, cannot
# pass. The compiler corpus in `tests/err/` uses the same shape.
EXPECTED_FILE = "expected_error.txt"

# This case's err file is not JSON at all, so its expected line says only that
# parsing failed. The decoder's own wording changes between Python releases.
JSON_DECODE_CASE = "mod_api_must_be_valid_json"
PARSE_ERROR_LINE = "parse: invalid JSON"

PathPart = Union[str, int]


def load_json(path: Union[str, Path]) -> Any:
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def format_path(path: Sequence[PathPart]) -> str:
    return "/".join(str(part) for part in path) or "<root>"


def render_errors(errors: Sequence[ValidationError]) -> List[str]:
    """One `path: message` line per error, sorted so the file is stable."""
    return sorted(
        f"{format_path(error.absolute_path)}: {error.message}" for error in errors
    )


def rendered_expectation(case_dir: Path, schema: Dict[str, Any]) -> List[str]:
    """Return the errors the err file raises, as the lines its txt should hold.

    A case whose err file cannot be parsed returns the one line that says so.
    The JSON decoder's message is left out because it changes between Python
    releases, and the rule is that the file must not parse at all.
    """
    err_text = (case_dir / "err_mod_api.json").read_text(encoding="utf-8")
    if case_dir.name == JSON_DECODE_CASE:
        try:
            json.loads(err_text)
        except JSONDecodeError:
            return [PARSE_ERROR_LINE]
        raise ValueError(
            f"{case_dir}: {JSON_DECODE_CASE}'s err_mod_api.json must not be valid JSON"
        )
    validator: Any = Draft7Validator(schema)
    return render_errors(list(validator.iter_errors(json.loads(err_text))))


def read_expectation(case_dir: Path) -> List[str]:
    text = (case_dir / EXPECTED_FILE).read_text(encoding="utf-8")
    return [line for line in text.splitlines() if line]


def check_case(case_dir: Path, schema: Dict[str, Any]) -> List[str]:
    """Return what is wrong with one case; an empty list means it holds."""
    expected_file = case_dir / EXPECTED_FILE
    if not expected_file.is_file():
        return [
            f"{case_dir}: missing {EXPECTED_FILE}; run "
            "`python mod_api_schema.py --write-expected` after writing the err file"
        ]

    try:
        ok_data = load_json(case_dir / "ok_mod_api.json")
    except (OSError, JSONDecodeError) as error:
        return [f"{case_dir}: could not read ok_mod_api.json: {error}"]

    validator: Any = Draft7Validator(schema)
    ok_errors = list(validator.iter_errors(ok_data))
    if ok_errors:
        return [
            f"{case_dir}: ok_mod_api.json must pass, but raised: "
            + "; ".join(render_errors(ok_errors))
        ]

    try:
        actual = rendered_expectation(case_dir, schema)
    except (OSError, JSONDecodeError) as error:
        return [f"{case_dir}: could not read err_mod_api.json: {error}"]
    except ValueError as error:
        return [str(error)]

    expected = read_expectation(case_dir)
    if not expected:
        return [
            f"{case_dir}: {EXPECTED_FILE} is empty, so the case would pass without "
            "proving anything; run `python mod_api_schema.py --write-expected`"
        ]
    if actual != expected:
        return [
            f"{case_dir}: err_mod_api.json failed differently than {EXPECTED_FILE} says.",
            f"  expected: {expected}",
            f"  actual:   {actual}",
            "  If the change is right, run `python mod_api_schema.py --write-expected`.",
        ]
    return []


def case_dirs() -> List[Path]:
    return sorted(p for p in Path("tests/mod_api_schema").iterdir() if p.is_dir())


def write_expected(schema: Dict[str, Any]) -> None:
    for case_dir in case_dirs():
        try:
            lines = rendered_expectation(case_dir, schema)
        except ValueError as error:
            print(f"FAIL: {error}")
            sys.exit(1)
        except (OSError, JSONDecodeError) as error:
            print(f"FAIL: {case_dir}: could not read err_mod_api.json: {error}")
            sys.exit(1)
        if not lines:
            print(
                f"FAIL: {case_dir}: err_mod_api.json passed validation, so there is "
                "nothing to write; fix the file instead of writing an empty expectation"
            )
            sys.exit(1)
        (case_dir / EXPECTED_FILE).write_text(
            "".join(line + "\n" for line in lines), encoding="utf-8"
        )
        print(f"wrote {case_dir / EXPECTED_FILE}")


def self_check(schema: Dict[str, Any]) -> None:
    """Prove a wrong expected_error.txt is rejected and a right one accepted.

    The arm copies a real case, so it runs the same check `main` runs.
    """
    source = Path("tests/mod_api_schema/class_must_be_object")
    with tempfile.TemporaryDirectory(prefix="grug-tests-schema-self-check-") as tmp_dir:
        case_dir = Path(tmp_dir) / source.name
        case_dir.mkdir()
        for name in ("ok_mod_api.json", "err_mod_api.json", EXPECTED_FILE):
            (case_dir / name).write_text(
                (source / name).read_text(encoding="utf-8"), encoding="utf-8"
            )
        if check_case(case_dir, schema):
            print("FAIL: the self-check rejected a case whose files match.")
            sys.exit(1)
        with (case_dir / EXPECTED_FILE).open("a", encoding="utf-8") as expected:
            expected.write("classes/Test: this line is not the real error\n")
        if not check_case(case_dir, schema):
            print("FAIL: the self-check accepted a wrong expected_error.txt.")
            sys.exit(1)
    print("SUCCESS: the self-check rejected a wrong expected_error.txt.")


def main() -> None:
    write = "--write-expected" in sys.argv[1:]
    extra = [arg for arg in sys.argv[1:] if arg != "--write-expected"]
    if extra:
        print(f"Error: unknown argument(s): {' '.join(extra)}")
        print("Usage: python mod_api_schema.py [--write-expected]")
        sys.exit(2)

    if not os.path.exists("mod_api_schema.json"):
        print("Error: mod_api_schema.json not found.")
        sys.exit(1)

    schema = load_json("mod_api_schema.json")
    directories = case_dirs()

    if write:
        write_expected(schema)
        return

    self_check(schema)

    # Each case carries both sides and their expected errors, so a directory
    # that lost one is caught instead of quietly proving less.
    for case_dir in directories:
        for name in ("ok_mod_api.json", "err_mod_api.json", EXPECTED_FILE):
            if not (case_dir / name).is_file():
                print(f"FAIL: {case_dir} is missing {name}.")
                sys.exit(1)

    validator: Any = Draft7Validator(schema)

    try:
        valid_data = load_json("mod_api.json")
        errors = list(validator.iter_errors(valid_data))
        if errors:
            print(
                "FAIL: mod_api.json failed schema validation.\n"
                + "\n".join(render_errors(errors))
            )
            sys.exit(1)
        print("SUCCESS: mod_api.json passed schema validation.")
    except FileNotFoundError:
        print("Warning: mod_api.json not found, skipping valid file check.")

    failures: List[str] = []
    for case_dir in directories:
        failures.extend(check_case(case_dir, schema))

    for semantic_file in sorted(Path("tests/mod_api_semantics").glob("*/*.json")):
        try:
            semantic_data = load_json(semantic_file)
        except (OSError, JSONDecodeError) as error:
            failures.append(f"{semantic_file}: could not read: {error}")
            continue
        errors = list(validator.iter_errors(semantic_data))
        if errors:
            failures.append(
                f"{semantic_file}: should pass, but raised: "
                + "; ".join(render_errors(errors))
            )

    if failures:
        for failure in failures:
            print(f"FAIL: {failure}")
        sys.exit(1)
    print(
        f"SUCCESS: all {len(directories)} schema cases match their {EXPECTED_FILE}."
    )


if __name__ == "__main__":
    main()