"""Verify that project headers only include interfaces available to their consumers."""

import posixpath
import re
import sys
from pathlib import Path


def check(root, graph):
    owners = {}
    links = {}
    errors = []
    for line in graph.read_text(encoding="utf-8").splitlines():
        target, dependencies, headers = line.split("|")
        links[target] = set(filter(None, dependencies.split(";")))
        for header in filter(None, headers.split(";")):
            if header in owners:
                errors.append(f"{header}: listed by both {owners[header]} and {target}")
            owners[header] = target

    for path in root.rglob("*.h"):
        header = path.relative_to(root).as_posix()
        if header not in owners:
            errors.append(f"{header}: missing from CMake target sources")
            continue
        target = owners[header]
        visible = {target}
        pending = [target]
        while pending:
            for dependency in links[pending.pop()] - visible:
                visible.add(dependency)
                pending.append(dependency)

        for number, line in enumerate(path.read_text(encoding="utf-8-sig").splitlines(), 1):
            match = re.match(r'^\s*#\s*include\s*[<"]([^">]+)[">]', line)
            if not match:
                continue
            name = match[1]
            local = posixpath.normpath(posixpath.join(posixpath.dirname(header), name))
            owner = owners.get(local) or owners.get(name)
            if owner and owner not in visible:
                errors.append(f"{header}:{number}: {target} includes {name} without a public dependency on {owner}")
    return errors


if __name__ == "__main__":
    problems = check(Path(sys.argv[1]).resolve(), Path(sys.argv[2]))
    if problems:
        sys.exit("\n".join(problems))
