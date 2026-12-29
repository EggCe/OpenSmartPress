#!/usr/bin/env python3
"""Checks the tool list of the MCP interface (TOOLS in src/web/mcp_web.cpp).

The list is a C++ raw string R"J(...)J" in the firmware and goes to the agent unchanged on tools/list.
Checked are: valid JSON, every tool has name, description and inputSchema (type object), and the names match
TOOL_LIST (assignment name -> function).

Call from the sketch directory: python tools/check_mcp.py   (also runs in .github/workflows/firmware.yml)
"""
import json
import pathlib
import re
import sys

SOURCE = pathlib.Path(__file__).resolve().parent.parent / "src" / "web" / "mcp_web.cpp"


def main() -> int:
    text = SOURCE.read_text(encoding="utf-8")
    raw = re.search(r'TOOLS\[\] = R"J\((.*?)\)J"', text, re.S)
    if not raw:
        print("ERROR: TOOLS not found")
        return 1
    try:
        tools = json.loads(raw.group(1))
    except json.JSONDecodeError as e:
        print(f"ERROR: TOOLS is not valid JSON: {e}")
        return 1
    errors = 0
    names = []
    for tool in tools.get("tools", []):
        name = tool.get("name", "?")
        names.append(name)
        schema = tool.get("inputSchema", {})
        if not tool.get("description") or schema.get("type") != "object":
            print(f"ERROR: tool {name}: description or inputSchema (type object) is missing")
            errors += 1
    table = re.search(r"TOOL_LIST\[\] = \{(.*?)\};", text, re.S)
    assigned = re.findall(r'\{"([a-z_]+)",', table.group(1)) if table else []
    if sorted(assigned) != sorted(names):
        print(f"ERROR: tools/list {sorted(names)} does not match TOOL_LIST {sorted(assigned)}")
        errors += 1
    if not names:
        print("ERROR: no tools")
        errors += 1
    print(f"{len(names)} MCP tools, {errors} errors")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
