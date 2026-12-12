#!/usr/bin/env python3
"""Validate the per-icon app layout.

Checks that every APP_ENTRY() has a matching apps/<id>/app_<id>.c with an
app_<id>_desc, that the source is in handheld-ui.mk, and that app modules do
not include main.c or another app's private header.
"""
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parents[1]
src = root / "src"
registry = (src / "apps" / "registry.inc").read_text()
mk = (root / "handheld-ui.mk").read_text()
ids = re.findall(r"^APP_ENTRY\((\w+)\)", registry, re.M)
errors = []

for app_id in ids:
    app_dir = src / "apps" / app_id
    source = app_dir / f"app_{app_id}.c"
    if not source.exists():
        errors.append(f"{app_id}: missing {source.relative_to(root)}")
        continue
    text = source.read_text()
    if f"app_{app_id}_desc" not in text:
        errors.append(f"{app_id}: app_{app_id}_desc not found in {source.name}")
    if f"apps/{app_id}/app_{app_id}.c" not in mk:
        errors.append(f"{app_id}: source missing from HANDHELD_UI_SOURCES")
    if '#include "main.c"' in text or '#include "main.h"' in text:
        errors.append(f"{app_id}: must not include main.c internals")

    for other in ids:
        if other == app_id:
            continue
        if f'#include "app_{other}' in text:
            errors.append(f"{app_id}: must not include app_{other} internals")

# The registry itself must not pull in app headers; descriptors are declared
# through the APP_ENTRY macro in app_registry.c.
registry_c = (src / "app_registry.c").read_text()
for app_id in ids:
    if f'#include "apps/{app_id}/' in registry_c:
        errors.append(f"app_registry.c: must not include apps/{app_id}/ headers")

if errors:
    print("app layout check failed:")
    for error in errors:
        print("  -", error)
    sys.exit(1)

print(f"app layout: {len(ids)} apps, sources/descriptors/registry consistent")
