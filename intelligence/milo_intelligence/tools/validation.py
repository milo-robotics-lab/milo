"""Check a model's tool arguments against the tool's declared schema.

A small subset of JSON Schema, enough for tool parameters: type, properties,
required, enum, minimum, maximum and items. Objects are strict by default:
an argument the schema does not declare is an error, not something to ignore.
"""

from __future__ import annotations

from typing import Any

_TYPES = {
    "object": dict,
    "array": list,
    "string": str,
    "boolean": bool,
}


def _is_type(value: Any, name: str) -> bool:
    if name == "number":
        return isinstance(value, (int, float)) and not isinstance(value, bool)
    if name == "integer":
        return isinstance(value, int) and not isinstance(value, bool)
    return isinstance(value, _TYPES[name])


def validate(schema: dict[str, Any], value: Any, path: str = "") -> list[str]:
    """Return a list of problems, empty when the value fits the schema."""
    where = path or "arguments"
    errors: list[str] = []

    expected = schema.get("type")
    if expected is not None:
        if expected != "number" and expected != "integer" and expected not in _TYPES:
            return [f"{where}: schema uses unsupported type '{expected}'"]
        if not _is_type(value, expected):
            return [f"{where}: expected {expected}, got {type(value).__name__}"]

    if "enum" in schema and value not in schema["enum"]:
        allowed = ", ".join(repr(option) for option in schema["enum"])
        errors.append(f"{where}: must be one of {allowed}")

    if isinstance(value, (int, float)) and not isinstance(value, bool):
        if "minimum" in schema and value < schema["minimum"]:
            errors.append(f"{where}: must be at least {schema['minimum']}")
        if "maximum" in schema and value > schema["maximum"]:
            errors.append(f"{where}: must be at most {schema['maximum']}")

    if isinstance(value, dict):
        properties = schema.get("properties", {})
        for name in schema.get("required", []):
            if name not in value:
                errors.append(f"{where}: missing required '{name}'")
        for name, item in value.items():
            if name in properties:
                errors += validate(properties[name], item, f"{path}.{name}" if path else name)
            elif not schema.get("additionalProperties", False):
                known = ", ".join(sorted(properties)) or "none"
                errors.append(f"{where}: unknown argument '{name}' (accepted: {known})")

    if isinstance(value, list) and "items" in schema:
        for index, item in enumerate(value):
            errors += validate(schema["items"], item, f"{where}[{index}]")

    return errors
