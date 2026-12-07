import glob
import json
import os
import sys
from pathlib import Path

from jsonschema import ValidationError, validate
from json.decoder import JSONDecodeError


def load_json(path: str):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def main():
    if not os.path.exists("mod_api_schema.json"):
        print("Error: mod_api_schema.json not found.")
        sys.exit(1)

    schema = load_json("mod_api_schema.json")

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

    # Validate that files in tests/err_mod_api/ intentionally FAIL
    err_files = glob.glob("tests/mod_api_schema/*/err_mod_api.json")
    for err_file in err_files:
        try:
            err_data = load_json(err_file)
            validate(instance=err_data, schema=schema)
            # If we reach here, the file passed when it shouldn't have
            print(f"FAIL: {err_file} SHOULD have failed validation, but it passed.")
            sys.exit(1)
        except ValidationError as e:
            # Expected outcome
            print(f"SUCCESS: {err_file} correctly failed schema validation.")
            print(f"  {e.message}")
        except JSONDecodeError as e:
            # Expected outcome
            print(f"SUCCESS: {err_file} correctly failed to parse")
            print(f"  {e}")
        except Exception as e:
            print(f"Error reading {err_file}: {e}")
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
