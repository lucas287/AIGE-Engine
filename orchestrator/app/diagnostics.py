"""Bounded compiler, CMake, and CTest diagnostic extraction."""
import re

MAX_DIAGNOSTICS = 50
MAX_MESSAGE_CHARS = 1000

_PATTERNS = [
    ("msvc", re.compile(r"^(?P<file>.+?)\((?P<line>\d+)(?:,(?P<column>\d+))?\)\s*:\s*(?P<severity>fatal error|error|warning)\s*(?P<code>[A-Za-z]+\d+)\s*:\s*(?P<message>.*)$", re.I)),
    ("gcc", re.compile(r"^(?P<file>.+?):(?P<line>\d+):(?P<column>\d+):\s*(?P<severity>fatal error|error|warning|note):\s*(?P<message>.*)$", re.I)),
    ("gcc", re.compile(r"^(?P<file>.+?):(?P<line>\d+):\s*(?P<severity>fatal error|error|warning|note):\s*(?P<message>.*)$", re.I)),
    ("cmake", re.compile(r"^CMake\s+(?P<severity>Error|Warning)\s+at\s+(?P<file>.+?):(?P<line>\d+)\s+\((?P<code>[^)]+)\):\s*(?P<message>.*)$", re.I)),
]

def parse_diagnostics(output: str) -> list[dict]:
    """Extract structured diagnostics from already-bounded build/test output."""
    found = []
    seen = set()
    for raw_line in output.splitlines():
        line = raw_line.strip()
        for tool, pattern in _PATTERNS:
            match = pattern.match(line)
            if not match:
                continue
            item = match.groupdict()
            severity = item["severity"].lower()
            diagnostic = {
                "tool": tool,
                "severity": severity,
                "file": (item.get("file") or "")[:500],
                "line": int(item["line"]) if item.get("line") else None,
                "column": int(item["column"]) if item.get("column") else None,
                "code": (item.get("code") or "")[:80] or None,
                "message": (item.get("message") or "")[:MAX_MESSAGE_CHARS],
            }
            key = tuple(diagnostic.values())
            if key not in seen:
                seen.add(key)
                found.append(diagnostic)
            break
        if len(found) >= MAX_DIAGNOSTICS:
            break

    # CTest summaries often omit source locations but identify failing test names.
    in_failed_tests = False
    for raw_line in output.splitlines():
        line = raw_line.strip()
        if line == "The following tests FAILED:":
            in_failed_tests = True
            continue
        if in_failed_tests:
            if not line:
                continue
            match = re.match(r"\d+\s*-\s*(.+?)\s*\((?:Failed|Timeout)\)", line, re.I)
            if match:
                name = match.group(1)[:200]
                diagnostic = {"tool": "ctest", "severity": "error", "file": None,
                              "line": None, "column": None, "code": None,
                              "message": f"Test failed: {name}"}
                key = tuple(diagnostic.values())
                if key not in seen and len(found) < MAX_DIAGNOSTICS:
                    seen.add(key)
                    found.append(diagnostic)
            elif not re.match(r"\d+\s*-", line):
                in_failed_tests = False
    return found
