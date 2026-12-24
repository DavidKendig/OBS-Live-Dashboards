# SPDX-FileCopyrightText: 2026 David Kendig
# SPDX-License-Identifier: AGPL-3.0-only
"""Prepare a new OBS 33 collection or stage two additions to LiveStream."""

import json
from pathlib import Path
import re
import sys
from uuid import NAMESPACE_URL, uuid5


SCENE = "OBS Live Dashboard"
BROWSER = "OBS Live Dashboard Camera"
SIZE = {"x": 1920, "y": 1080}
CANVAS = "6c69626f-6273-4c00-9d88-c5136d61696e"  # libobs main canvas


def source(name, kind, settings):
    return {
        "name": name, "id": kind, "versioned_id": kind,
        "uuid": str(uuid5(NAMESPACE_URL, "urn:obs-live-dashboard:obs:" + kind)),
        "settings": settings, "enabled": True, "mixers": 0,
    }


def collection(url):
    browser = source(BROWSER, "browser_source", {
        "url": url, "is_local_file": False, "width": 1920, "height": 1080,
        "fps_custom": True, "fps": 30, "restart_when_active": True,
        "shutdown": True, "reroute_audio": True, "webpage_control_level": 0,
    })
    browser["muted"] = True
    item = {
        "name": BROWSER, "source_uuid": browser["uuid"], "id": 1,
        "visible": True, "align": 5, "pos": {"x": 0, "y": 0},
        "pos_rel": {"x": -1920 / 1080, "y": -1.0},
        "scale": {"x": 1.0, "y": 1.0}, "scale_rel": {"x": 1.0, "y": 1.0},
        "scale_ref": SIZE,
    }
    scene = source(SCENE, "scene", {"items": [item], "id_counter": 1, "custom_size": False})
    scene["canvas_uuid"] = CANVAS
    return {
        "name": SCENE, "version": 2, "resolution": SIZE, "sources": [browser, scene],
        "scene_order": [{"name": SCENE}], "current_scene": SCENE, "current_program_scene": SCENE,
        "groups": [], "current_transition": "Fade", "transition_duration": 300,
    }


def unique_keys(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        sys.exit("Duplicate JSON key. Existing OBS data left untouched.")
    return result


def append_arrays(text, data, additions):
    # Walk only the top-level members. Insert before the closing brackets to
    # retain every byte of OBS's existing sources, settings, and plugin data.
    decoder = json.JSONDecoder()
    pos = text.index("{") + 1
    inserts = []
    whitespace = re.compile(r"\s*")
    for key in data:
        _, end = decoder.raw_decode(text, text.index('"', pos))
        pos = whitespace.match(text, text.index(":", end) + 1).end()
        _, pos = decoder.raw_decode(text, pos)
        if key in additions:
            extra = ", ".join(json.dumps(entry) for entry in additions[key])
            inserts.append((pos - 1, (", " if data[key] else "") + extra))
            data[key].extend(additions[key])
    for pos, extra in reversed(inserts):
        text = text[:pos] + extra + text[pos:]
    if json.loads(text, object_pairs_hook=unique_keys) != data:
        sys.exit("OBS collection validation failed.")
    return text


def install(target, desired):
    raw = target.read_bytes()
    text = raw.decode("utf-8-sig")
    data = json.loads(text, object_pairs_hook=unique_keys)
    if (data["name"] != "LiveStream" or data["version"] != 2 or data["resolution"] != SIZE
            or not isinstance(data["sources"], list) or not isinstance(data["scene_order"], list)):
        sys.exit("Expected the 1920x1080 LiveStream collection. Omit -Install for a standalone export.")

    browser, scene = desired["sources"]
    entries = data["sources"] + data.get("groups", [])
    names = {BROWSER.casefold(), SCENE.casefold()}
    ids = {browser["uuid"], scene["uuid"]}
    matches = [s for s in entries if s["name"].casefold() in names or s.get("uuid") in ids]
    ordered = [s for s in data["scene_order"] if s["name"].casefold() in names]
    if matches or ordered:
        by_id = {s.get("uuid"): s for s in matches}
        cam = by_id.get(browser["uuid"], {})
        existing = by_id.get(scene["uuid"], {})
        items = existing.get("settings", {}).get("items", [])
        if (len(matches) == 2 and len(ordered) == 1 and ordered[0]["name"] == SCENE
                and cam.get("name") == BROWSER and cam.get("id") == "browser_source"
                and cam["settings"].get("url") == browser["settings"]["url"]
                and existing.get("name") == SCENE and existing.get("id") == "scene"
                and len(items) == 1 and items[0].get("source_uuid") == browser["uuid"]):
            print("OBS Live Dashboard is already installed.")
            return None
        sys.exit("Conflicting OBS Live Dashboard source or scene. Nothing overwritten.")

    updated = append_arrays(text, data, {key: desired[key] for key in ("sources", "scene_order")})
    return updated.encode("utf-8-sig" if raw.startswith(b"\xef\xbb\xbf") else "utf-8")


def main():
    mode, target, stage = sys.argv[1:]
    target = Path(target)
    url = sys.stdin.read().rstrip("\r\n")
    if not re.fullmatch(r"http://127\.0\.0\.1:17863/[a-fA-F0-9]{32}/obs", url):
        sys.exit("Invalid OBS Live Dashboard output URL.")
    desired = collection(url)
    if mode == "install":
        payload = install(target, desired)
    elif mode == "export":
        payload = (json.dumps(desired, indent=2) + "\n").encode("utf-8")
        if target.exists():
            if target.read_bytes() != payload:
                sys.exit("OBS Live Dashboard.json already exists. Move it aside to export a new copy.")
            print("OBS Live Dashboard.json is already up to date.")
            return
    else:
        sys.exit("Unknown OBS setup mode.")
    if payload is not None:
        with Path(stage).open("xb") as output:
            output.write(payload)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, AttributeError, TypeError, IndexError, RecursionError):
        sys.exit("Could not read or validate the OBS data. No changes made.")
