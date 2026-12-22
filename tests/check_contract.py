#!/usr/bin/env python3
"""Checks what Kladde asks of HealthLog (tests/contract.yaml) against HealthLog's OpenAPI file.

Usage: check_contract.py <openapi.yaml>
       HEALTHLOG_OPENAPI=<openapi.yaml> ctest -R healthlog_contract

HealthLog's file is not copied here (PolyForm Noncommercial). Without it, or without PyYAML,
the check is skipped (exit 77).
"""
import os
import sys
from pathlib import Path

SKIPPED = 77
OK_STATUS = ("200", "201")

try:
    import yaml
except ImportError:
    print("skipped: PyYAML is missing")
    sys.exit(SKIPPED)


def deref(api, schema):
    while "$ref" in schema:
        schema = api["components"]["schemas"][schema["$ref"].split("/")[-1]]
    return schema


def variants(api, schema):
    """The schema and every branch of its anyOf, oneOf, allOf."""
    schema = deref(api, schema)
    yield schema
    for key in ("anyOf", "oneOf", "allOf"):
        for branch in schema.get(key, []):
            yield from variants(api, branch)


def step(api, schemas, name):
    """One level down: a property, or "*" for the items of a list."""
    found = []
    for schema in schemas:
        for v in variants(api, schema):
            if name == "*":
                found += [v["items"]] if "items" in v else []
            elif name in v.get("properties", {}):
                found.append(v["properties"][name])
    return found


def missing(api, schema, field):
    """Whether e.g. "data.metrics.*.kind" is not in the schema."""
    schemas = [schema]
    for name in field.split("."):
        schemas = step(api, schemas, name)
        if not schemas:
            return True
    return False


def absent(api, schema, fields):
    return [f for f in fields if missing(api, schema, f)]


def body_schema(part):
    return next(iter(part["content"].values()))["schema"]


def check(api, call):
    where = f"{call['method'].upper()} {call['path']}"
    operation = api["paths"].get(call["path"], {}).get(call["method"])
    if not operation:
        return [f"{where}: gone"]

    lacks = []
    if call.get("sends"):
        schema = body_schema(operation["requestBody"])
        lacks += [f"does not take {f}" for f in absent(api, schema, call["sends"])]

    if call.get("reads"):
        answer = next(operation["responses"][s] for s in OK_STATUS if s in operation["responses"])
        lacks += [f"does not answer {f}" for f in absent(api, body_schema(answer), call["reads"])]

    for status, fields in call.get("refuses", {}).items():
        schema = body_schema(operation["responses"][str(status)])
        lacks += [f"{status} does not answer {f}" for f in absent(api, schema, fields)]

    known = {p["name"] for p in operation.get("parameters", []) if "name" in p}
    lacks += [f"no parameter {q}" for q in call.get("query", []) if q not in known]
    return [f"{where}: {lack}" for lack in lacks]


def main():
    source = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("HEALTHLOG_OPENAPI", "")
    if not source:
        print("skipped: HEALTHLOG_OPENAPI is not set")
        return SKIPPED

    api = yaml.load(Path(source).read_text(), Loader=getattr(yaml, "CSafeLoader", yaml.SafeLoader))
    calls = yaml.safe_load((Path(__file__).parent / "contract.yaml").read_text())
    problems = [p for call in calls for p in check(api, call)]
    for p in problems:
        print(p)
    print(f"HealthLog {api['info']['version']}: {len(calls)} calls, {len(problems)} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
