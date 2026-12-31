"""Check static asset references against the files shipped in the runtime ZIP."""

import json
import re
import struct
import sys
from pathlib import Path
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = "packaging/runtime-assets.txt"
# Loaded directly by AppConfig, DemoScene, DemoBootstrapRunner and NeneEngineApp.
STARTUP_ASSETS = ("assets/config/engine.json", "assets/scenes/demo.json",
                  "assets/models/spawn_manifest.json", "assets/engine/shaders/textured_mesh.shader")
PATH_FIELDS = {"meshPath", "texturePath", "shaderPath", "modelPath", "stateMachinePath",
               "instanceConfigPath", "scriptPath"}


def check_path(path):
    if (not path.startswith("assets/") or any(c in path for c in '\\:;\0')
            or any(part in ("", ".", "..") or part.endswith((" ", ".")) for part in path.split("/"))):
        raise ValueError(f"invalid asset path: {path!r}")


def json_paths(value):
    if isinstance(value, list):
        for item in value:
            yield from json_paths(item)
    elif isinstance(value, dict):
        for key, item in value.items():
            if key in PATH_FIELDS:
                if not isinstance(item, str):
                    raise ValueError(f"{key} must be a string")
                if item:
                    yield "assets/scripts/" + item if key == "scriptPath" else item
            else:
                yield from json_paths(item)


# Only literal Lua calls are statically resolvable. Skip comments and unrelated strings.
LUA_TOKEN = re.compile(
    r"""--\[\[.*?\]\]|--[^\n]*|\[\[.*?\]\]|"""
    r"""\b(require|nene\.world\.(?:spawn|load_level))\s*\(?\s*(["'])([^"'\n]+)\2(?!\s*\.\.)|"""
    r"""["'](?:\\.|[^"'\\])*["']""", re.DOTALL
)


def lua_paths(root, source):
    for match in LUA_TOKEN.finditer(source):
        call, _, name = match.groups()
        if not call:
            continue
        if call == "require":
            module = name.replace(".", "/")
            candidates = [f"assets/scripts/{base}{module}{suffix}"
                          for base in ("", "modules/") for suffix in (".lua", "/init.lua")]
            for candidate in candidates:
                check_path(candidate)
                if (root / candidate).is_file():
                    yield candidate
                    break
            else:
                raise ValueError(f"missing Lua module: {name}")
        elif call == "nene.world.spawn":
            yield "assets/prefabs/" + name + ("" if name.endswith(".prefab.json") else ".prefab.json")
        else:
            yield "assets/scenes/" + name


def references(root, asset):
    path = root / asset
    suffix = path.suffix.lower()
    base = asset.rsplit("/", 1)[0] + "/"
    if suffix in (".png", ".jpg", ".jpeg"):
        metadata = path.with_suffix(".texture.json")
        if metadata.is_file():
            yield metadata.relative_to(root).as_posix()
    elif suffix == ".json":
        yield from json_paths(json.loads(path.read_text(encoding="utf-8-sig")))
    elif suffix == ".shader":
        shader = json.loads(path.read_text(encoding="utf-8-sig"))
        for stage in ("vertex", "pixel"):
            yield base + shader[stage]
    elif suffix in (".gltf", ".glb"):
        if suffix == ".glb":
            with path.open("rb") as stream:
                magic, version, _, size, kind = struct.unpack("<4sIII4s", stream.read(20))
                if (magic, version, kind) != (b"glTF", 2, b"JSON"):
                    raise ValueError("invalid GLB header")
                model = json.loads(stream.read(size))
        else:
            model = json.loads(path.read_text(encoding="utf-8-sig"))
        for key in ("buffers", "images"):
            for resource in model.get(key, []):
                uri = resource.get("uri")
                if uri and not uri.startswith("data:"):
                    yield base + unquote(uri)
    elif suffix in (".obj", ".mtl"):
        with path.open(encoding="utf-8-sig") as stream:
            for line in stream:
                fields = line.partition("#")[0].split(maxsplit=1)
                if fields and (fields[0] in ("mtllib", "bump", "disp", "decal", "norm")
                               or fields[0].startswith("map_")):
                    yield base + fields[1].strip()
    elif suffix == ".lua":
        yield from lua_paths(root, path.read_text(encoding="utf-8-sig"))


def validate(root):
    entries = (root / MANIFEST).read_text(encoding="utf-8-sig").splitlines()
    assets = set()
    seen = set()
    errors = []
    for line, asset in enumerate(entries, 1):
        try:
            check_path(asset)
            if asset.casefold() in seen:
                raise ValueError(f"duplicate asset: {asset}")
            seen.add(asset.casefold())
            path = root / asset
            if not path.is_file() or (root / "assets").resolve() not in path.resolve().parents:
                raise ValueError(f"missing or external asset: {asset}")
            assets.add(asset)
        except (OSError, ValueError) as error:
            errors.append(f"{MANIFEST}:{line}: {error}")

    for asset in STARTUP_ASSETS:
        if asset not in assets:
            errors.append(f"{MANIFEST}: missing startup asset: {asset}")

    for asset in sorted(assets):
        try:
            for target in references(root, asset):
                check_path(target)
                if target not in assets:
                    reason = "not in manifest" if (root / target).is_file() else "missing file"
                    errors.append(f"{asset} -> {target}: {reason}")
        except (OSError, ValueError, KeyError, TypeError, IndexError, AttributeError, struct.error) as error:
            errors.append(f"{asset}: {error}")
    return errors


if __name__ == "__main__":
    problems = validate(ROOT)
    if problems:
        sys.exit("\n".join(problems))
    print("Runtime asset validation passed.")
