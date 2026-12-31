import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import validate_runtime_assets as validator


class RuntimeAssetsTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.entries = []
        for asset in validator.STARTUP_ASSETS:
            if asset.endswith(".shader"):
                self.add(asset, '{"vertex":"mesh.vsh","pixel":"mesh.psh"}')
                self.add("assets/engine/shaders/mesh.vsh")
                self.add("assets/engine/shaders/mesh.psh")
            else:
                self.add(asset, "{}")

    def add(self, name, data=""):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(data, encoding="utf-8")
        self.entries.append(name)

    def errors(self):
        manifest = self.root / validator.MANIFEST
        manifest.parent.mkdir(exist_ok=True)
        manifest.write_text("\n".join(self.entries), encoding="utf-8")
        return validator.validate(self.root)

    def test_manifest(self):
        self.entries.extend(["assets/CONFIG/engine.json", "assets/../file", "assets//file",
                             "C:/file", "assets/absent.png"])
        self.entries.remove("assets/models/spawn_manifest.json")
        errors = self.errors()
        self.assertEqual(len(errors), 6, errors)
        for reason in ("duplicate", "missing startup", "missing or external", "invalid asset"):
            self.assertIn(reason, "\n".join(errors))

    def test_scene_and_prefab(self):
        self.add("assets/scenes/play.json", '{"entities":[{"scriptPath":"play.lua","meshPath":""}]}')
        self.add("assets/scripts/play.lua", """
            -- require("ignored")
            local x = require("util.math")
            nene.world.spawn('player', position)
            nene.world.load_level("play.json")
        """)
        self.add("assets/scripts/modules/util/math/init.lua")
        self.add("assets/prefabs/player.prefab.json", '{"texturePath":"assets/hero.png"}')
        self.add("assets/hero.png")
        self.add("assets/hero.texture.json", "{}")
        self.assertEqual(self.errors(), [])
        self.entries.remove("assets/hero.texture.json")
        self.entries.remove("assets/prefabs/player.prefab.json")
        self.entries.remove("assets/scripts/modules/util/math/init.lua")
        errors = self.errors()
        self.assertEqual(len(errors), 3, errors)
        self.assertTrue(all("not in manifest" in error for error in errors))

    def test_model_and_shader(self):
        self.add("assets/models/demo.obj", "mtllib demo.mtl")
        self.add("assets/models/demo.mtl", "map_Kd face.png")
        self.add("assets/models/demo.gltf", json.dumps({
            "buffers": [{"uri": "data:application/octet-stream;base64,AA=="}, {"uri": "demo.bin"}],
            "images": [{"uri": "face%20texture.png"}],
        }))
        self.entries.remove("assets/engine/shaders/mesh.vsh")
        errors = self.errors()
        self.assertEqual(len(errors), 4, errors)
        for target in ("face.png", "face texture.png", "demo.bin", "mesh.vsh"):
            self.assertIn(target, "\n".join(errors))

    def test_invalid_references(self):
        self.add("assets/scenes/bad.json", '{"meshPath":"assets/../../escape.obj"}')
        self.add("assets/scripts/run.lua", 'require("absent")')
        self.add("assets/models/bad.glb", "bad")
        self.add("assets/prefabs/bad.prefab.json", "{")
        errors = self.errors()
        self.assertEqual(len(errors), 4, errors)
        for asset in self.entries[-4:]:
            self.assertIn(asset, "\n".join(errors))


if __name__ == "__main__":
    unittest.main()
