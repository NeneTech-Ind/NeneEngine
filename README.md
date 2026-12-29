![NeneEngine](docs/assets/banner.png)

<p align="center">
  <a href="LICENSE.txt"><img alt="NeneEngine Non-Commercial License 1.0" src="https://img.shields.io/badge/license-Non--Commercial%201.0-6B3FC4?labelColor=1E1A24"></a>
  <a href="LICENSE.txt"><img alt="commercial use: restricted" src="https://img.shields.io/badge/commercial%20use-restricted-C44545?labelColor=1E1A24"></a>
  <a href="LICENSE.txt"><img alt="attribution: required" src="https://img.shields.io/badge/attribution-required-39865A?labelColor=1E1A24"></a>
</p>

<p align="center">
  <a href="#getting-started"><img alt="platform: windows" src="https://img.shields.io/badge/platform-windows-6B3FC4?labelColor=1E1A24"></a>
  <a href="https://en.cppreference.com/w/cpp/20"><img alt="C++: 20" src="https://img.shields.io/badge/C%2B%2B-20-6B3FC4?logo=cplusplus&logoColor=F4EDF2&labelColor=1E1A24"></a>
  <a href="https://github.com/NeneTech-Ind/NeneEngine/commits/main"><img alt="last commit" src="https://img.shields.io/github/last-commit/NeneTech-Ind/NeneEngine/main?color=6B3FC4&labelColor=1E1A24&label=last%20commit"></a>
</p>

<p align="center"><b>A small C++20 game engine for Windows with a built-in editor</b></p>

<img align="right" width="96" alt="" src="docs/assets/stickers/mascot_wave.png">

NeneEngine renders with DirectX 12 and keeps its world in an Entity-Component-System, with Jolt for physics and an editor. Engine settings, scenes and asset descriptions are plain JSON files, so you can change them without recompiling.

Built with [Diligent Engine](https://github.com/DiligentGraphics/DiligentEngine), [EnTT](https://github.com/skypjack/entt), [Jolt Physics](https://github.com/jrouwe/JoltPhysics), [Dear ImGui](https://github.com/ocornut/imgui), [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo), [Assimp](https://github.com/assimp/assimp), [ozz-animation](https://github.com/guillaumeblanc/ozz-animation), [EASTL](https://github.com/electronicarts/EASTL), [enkiTS](https://github.com/dougbinks/enkiTS), [spdlog](https://github.com/gabime/spdlog), [Tracy](https://github.com/wolfpld/tracy), [Lua](https://www.lua.org/) and [sol2](https://github.com/ThePhD/sol2).

<picture>
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/screenshots/main-day.png">
  <img alt="NeneEngine editor with the demo scene" src="docs/assets/screenshots/main-evening.png">
</picture>

## Features

<img align="right" width="96" alt="" src="docs/assets/stickers/mascot_cheer.png">

### Editor

- Dockable Hierarchy, Inspector, Viewport, Asset Browser and Statistics panels
- Frame time graph and percentiles in the Statistics panel, with job system switches for render preparation, movement and physics
- Edit and Play modes: Play snapshots the scene, Stop restores it
- Undo and redo for component changes
- Transform gizmo for moving, rotating and scaling in local or world space
- Saving and loading scenes, with a prompt to save unsaved changes
- Material editing in the Inspector: colors, textures and shaders
- Drag and drop of models and textures from the Asset Browser
- Evening and Day themes, Lucide icons, a chibi mascot and scaling with monitor DPI

### Runtime

- DirectX 12 renderer through Diligent Engine with textured meshes and built-in primitives
- Multiple windows sharing one D3D12 device, each with its own camera and input focus
- ECS on EnTT with an event bus, scene hierarchy and systems for movement, player control, cameras, physics and rendering
- Jolt physics with static and dynamic bodies, collision events and a collider debug view
- Model import through Assimp, as one entity or one entity per mesh part
- Asynchronous asset loading on streaming workers, with GPU uploads spread over several frames
- Job system on enkiTS, shared by physics, movement and render preparation
- Thread-safe resource manager with typed loaders and caching
- Game state machine with Play and Pause
- Hot reload of the clear color and input bindings from the engine config
- CPU profiling with Tracy in Debug and Release builds

## Getting started

<img align="right" width="96" alt="" src="docs/assets/stickers/mascot_tip.png">

### Requirements

- Windows x64
- Visual Studio with the MSVC toolchain
- CMake 3.30 or newer and Ninja
- [vcpkg](https://github.com/microsoft/vcpkg) with the `VCPKG_ROOT` environment variable set

### Build

Clone with submodules, then configure and build from a Visual Studio developer prompt:

```bash
git clone --recurse-submodules https://github.com/NeneTech-Ind/NeneEngine.git
```

```bash
cmake --preset x64-debug
cmake --build out/build/x64-debug --config Debug
```

Use the `x64-release` preset and `out/build/x64-release` for a Release build. vcpkg installs the remaining dependencies during configure.

To get a self-contained folder with the executable, DLLs and assets in `out/install/x64-debug/`:

```bash
cmake --install out/build/x64-debug --config Debug --component Runtime
```

To pack a Release build into `out/package/NeneEngine-<version>-win64.zip`:

```bash
cpack --config out/build/x64-release/CPackConfig.cmake
```

### Run

Start `NeneEngine.exe`. The editor opens the demo scene from `assets/scenes/demo.json` in Edit mode. A stress scene with ten thousand cubes, `assets/scenes/stress/cube_hierarchy.json`, can be opened from the File menu. Each run writes a separate `nene_engine-<date>-<time>-<timestamp>-<pid>.log` file in `%LOCALAPPDATA%/NeneEngine/logs/`.

| Option                | Effect                                                                  |
| --------------------- | ----------------------------------------------------------------------- |
| `--smoke-test`        | Initializes the engine, loads the scene and exits before the frame loop |
| `--wait-for-profiler` | Waits up to 30 seconds for a Tracy profiler to connect before starting  |

The `NENEENGINE_ENABLE_TRACY` CMake option turns Tracy on and is on by default. Tracy records only while a profiler is connected.
The engine uses Tracy 0.15.0; connect with the matching 0.15 profiler.

### Controls

| Keys                     | Action                               |
| ------------------------ | ------------------------------------ |
| `Ctrl+P`                 | Enter or leave Play mode             |
| `Ctrl+Z`, `Ctrl+Y`       | Undo, redo                           |
| `Ctrl+S`, `Ctrl+Shift+S` | Save scene, save scene as            |
| `Ctrl+O`                 | Load scene                           |
| `W`, `E`, `R`            | Move, rotate, scale gizmo            |
| `X`                      | Switch gizmo between local and world |
| `F3`                     | Show or hide colliders               |

### Lua scripting in VS Code

Put helper modules in `assets/scripts/modules/` and load them by name, for example `require("duel_rules")`. The editor's Script menu skips the `modules/` and `meta/` folders.

For Lua completion in a source checkout, install the Lua extension (`sumneko.lua`) with LuaLS 3.16.0 or later and open `assets/scripts` as a folder in VS Code. The folder's `.luarc.json` selects Lua 5.5 to match the engine and loads the engine API definitions from `meta/nene.lua`.

In a Lua script under `assets/scripts`, type `nene.` and press `Ctrl+Space` to see the available API members. Use `---@field` on the behaviour class to give LuaLS the types of fields copied from `Behaviour.fields` onto `self`.

Declare field defaults in `fields` and add optional editor metadata separately:

```lua
Mover.fields = { speed = 4.0, enabled = true, mode = "walk" }
Mover.field_metadata = {
    speed = { type = "float", min = 0, max = 10 },
    enabled = { type = "bool" },
    mode = { type = "enum", options = { "walk", "run" } },
}
```

Supported types are `bool`, `int`, `float`, `string`, `vec3` and string-valued `enum`. For a numeric range, set both `min` and `max`. For an enum, provide a nonempty `options` array that includes the default. Write float defaults as Lua floats (for example `4.0`). Fields without metadata continue to work. The inspector highlights invalid edits and does not apply them to the component.

```lua
---@class Mover : nene.Behaviour
---@field speed number
local Mover = nene.Behaviour:extend()

Mover.fields = { speed = 3.0 }

function Mover:on_start()
    nene.log.info(tostring(self.speed))
end

return Mover
```

Inside `on_start`, use `Ctrl+Space` after `self.` to look for `speed`, then hover over `self.speed` to check its type.

#### Debug Lua in Play mode

<img align="right" width="96" alt="" src="docs/assets/stickers/mascot_surprise.png">

Build NeneEngine in x64 Debug, then open the repository root in VS Code. Install [OneLuaPro Local Lua Debugger](https://marketplace.visualstudio.com/items?itemName=OneLuaPro.oneluapro-local-lua-debugger) for Lua 5.5. If you have `tomblind.local-lua-debugger-vscode` installed, disable it for this workspace so OneLuaPro handles the `lua-local` launch profile.

Set a breakpoint on an executable line in a Lua behaviour callback. In
**Run and Debug**, select **NeneEngine: Debug Lua** and press `F5`. Open your
scene in NeneEngine, enter Play mode and trigger the callback.

When VS Code pauses at the breakpoint, select the callback in **Call Stack**.
**Variables** shows the callback's local variables and `self`.

## Project layout

| Path        | Contents                                                                                        |
| ----------- | ----------------------------------------------------------------------------------------------- |
| `include/`  | Public headers, one folder per module                                                           |
| `src/`      | Sources: `App`, `Core`, `ECS`, `Editor`, `GameStates`, `Graphics`, `Input`, `Platform`, `Scene` |
| `assets/`   | Engine config, scenes, models, shaders, fonts and editor artwork                                |
| `external/` | Submodules: Diligent Engine, Dear ImGui, ImGuizmo, ozz-animation                                |
| `docs/`     | Project conventions and README artwork                                                          |

<img align="right" width="96" alt="" src="docs/assets/stickers/mascot_peek.png">

Editor artwork, fonts and built-in shaders live in `assets/engine/`. The startup demo is in `assets/scenes/`, with feature examples in `assets/scenes/examples/` and stress scenes in `assets/scenes/stress/`. Models are in `assets/models/` and scripts in `assets/scripts/`. The Asset Browser skips `assets/engine/`.

The [runtime asset manifest](packaging/runtime-assets.txt) lists the files installed under `assets/`. Add new files there when a shipped scene, model or script needs them. Keep one repository-relative path per line. Local files, LuaLS metadata and source artwork stay out of the ZIP. The depth sorting example and render stress scene use the models and textures in `assets/benchmarks/render_workload/`.

The editor saves the theme to `%LOCALAPPDATA%/NeneEngine/editor_theme.json` and the window layout to `%LOCALAPPDATA%/NeneEngine/imgui.ini`. Logs are in `%LOCALAPPDATA%/NeneEngine/logs/`. At startup, the editor keeps the 20 most recent logs. Older logs that are still open are kept until a later startup.


## Contributing

<img align="right" width="96" alt="" src="docs/assets/stickers/mascot_salute.png">

Only developers who have been granted access to this repository can currently create new branches. Pull requests are temporarily unavailable.

Read the [Git conventions](docs/conventions/git-convention.md) and [naming conventions](docs/conventions/naming-convention.md) before opening a branch.

## AI-assisted development

We use AI tools to draft and revise code, investigate bugs, and write documentation. Project maintainers review AI-assisted changes before merging.

We also use AI to generate mascot illustrations for stickers and banners, based on the project's original mascot design.

## Authors

- [BennySpace](https://github.com/BennySpace) (Daniil Vlasov)
- [Wesdmond](https://github.com/Wesdmond) (Timofey Shabanov)
- [AmuroVP](https://github.com/AmuroVP) (Ivan Korotikhin)

## License

<img align="right" width="96" alt="" src="docs/assets/stickers/mascot_heart.png">

The [NeneEngine Non-Commercial License 1.0](LICENSE.txt) allows you to use, modify and distribute the engine for non-commercial purposes with attribution. Commercial use requires prior written permission from the relevant copyright holders.

Keep the credit in section 3 with your project and display it when you share the project. Include `LICENSE.txt` whenever you distribute the engine, including a runtime bundled with a game.

The same license covers the project's original mascot artwork, banners, application icon and NeneFont logo. See [Artwork and branding](assets/engine/BRANDING.txt) for details and screenshot credits.

Third-party libraries, fonts, icons and models keep their own licenses, listed in [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).
