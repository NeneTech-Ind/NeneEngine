# Windows build performance

Run from the repository root in an x64 Visual Studio developer shell with
PowerShell 7.2+, CMake, Ninja, Git and the usual vcpkg setup. Keep the checkout
idle. The script touches `src/Core/GameTimer.cpp` and `include/ECS/World.h`
one at a time and restores their timestamps in a finally block. It does not
edit their contents. Other build trees and file watchers can see those touches.

```powershell
./tools/Measure-BuildPerformance.ps1 -Configuration Release -Jobs 12
# Optional full run with two additional clean builds
./tools/Measure-BuildPerformance.ps1 -Configuration Release -Jobs 12 -Sccache C:/tools/sccache.exe
```

Each invocation creates a disposable tree under `out/performance/<preset>-<timestamp>`.
Use the same compiler, configuration, parallelism and machine for comparisons.
The preset leaves toolset selection to the developer shell. Check the actual
compiler path in `environment.txt`. Repeat runs and compare medians before
changing defaults. Dependency installation and CMake configuration are timed
separately from compilation. Filesystem and vcpkg caches carry over.

* `summary.csv` records wall time, object outputs (including PCH objects),
  test objects and the duration of the edge producing `NeneEngine.exe`.
  This edge includes post-build commands. The tests row includes CTest.
* Each scenario has a command log and a CSV of changed Ninja outputs ordered
  by elapsed milliseconds. Parallel edges overlap and a DLL and import library
  can share an edge. Adding rows overestimates build time.
* With sccache, use a shell free of custom cache settings. The script starts
  a separate local server, restores PCH, sets the C++ launcher and cleans
  build outputs before each pass. The second pass retains the first pass's
  cache in the same path. Inspect `cache-*.json` for hits, misses and exclusions.
  Compare `*-deps.txt` for the direct include of `Core/GameTimer.h` before
  trusting incremental builds. This probe covers one translation unit.

## Release sample

One local run of `ee3e741` on an i7-14700K with 12 jobs, x64 MSVC
14.52.37025, CMake 4.3.1-msvc1 and Ninja 1.13.2. Initial configure took
47.45 s. These values are observations, not CI thresholds.

| Scenario | Seconds | Objects | Editor link edge, s |
| --- | ---: | ---: | ---: |
| Clean editor with PCH | 65.71 | 467 | 3.63 |
| Unchanged | 0.25 | 0 | — |
| Touch GameTimer.cpp | 5.08 | 1 | 3.49 |
| Touch World.h | 22.40 | 58 | 3.84 |
| Build and run check-tests | 20.89 | 12 | — |
| Return to editor | 0.27 | 0 | — |
| Clean editor without PCH | 62.59 | 463 | 3.40 |
| Clean editor with PCH, cold sccache | 70.78 | 467 | 4.00 |
| Clean editor with PCH, warm sccache | 35.29 | 467 | 3.78 |

The longest project compilations were `SceneSerializer.cpp` (7.35 s),
`ScriptEngine.cpp` (6.04 s) and `WorldBindings.cpp` (5.90 s). The editor
link edge accounted for 69% of the single-source rebuild. Profile linking
and asset staging separately, then investigate the includes that make
`World.h` changes expensive. The PCH comparison used a fixed order and the
second build benefited from already-read files. Keep the existing defaults
until repeated runs in both orders confirm a benefit.

## Why sccache remains opt-in for measurements

With sccache 0.23.0, 258 of 347 C++ requests missed on the cold pass and
all 258 hit on the warm pass. PCH flags excluded the remaining requests
(`/Fp` on 85 and `/Yc` on four). The warm editor passed `--smoke-test`.

On this Russian-language MSVC installation, the launcher produced garbled
`/showIncludes` prefixes. Ninja recorded zero dependencies for
`GameTimer.cpp.obj` on a cache hit. Touching `include/Core/GameTimer.h` and
building that object returned `no work to do`. Without the launcher, Ninja
recorded the header and rebuilt the object. Keep the launcher out of shared
presets and CI until both misses and hits preserve header tracking.

Debug information needs separate validation. A small MSVC probe compiled,
linked with `/DEBUG` and ran twice with each of `/Z7` and `/Zi`. Each mode
gave one miss and one hit with a single source and stable output paths.
With two sources sharing a compiler PDB (`/Zi /FS /Fdshared.pdb`), two of
four compilations were uncacheable. Repeat the project measurements in
Debug and RelWithDebInfo before drawing conclusions about those builds.
