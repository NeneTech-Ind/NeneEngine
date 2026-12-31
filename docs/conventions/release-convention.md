# Release Convention

As release maintainer, build and test the Windows x64 runtime and symbols packages from the local tag. When you push the tag, the [Windows build and release workflow](../../.github/workflows/windows-release.yml) builds a fresh pair and attaches both verified ZIPs to a draft release.

## Prepare the release

Follow the [Git conventions for releases](git-convention.md#releases) to check the release branch, bump the version in the root `CMakeLists.txt`, merge into `main`, and create the annotated `vX.Y.Z` tag. For a hotfix, follow the [hotfix steps](git-convention.md#hotfixes) to prepare the merge and tag.

Build and test both packages from the local tag before pushing `main` and the tag. Use the same version in CMake (`X.Y.Z`), in the tag (`vX.Y.Z`), and in both ZIP names.

## Check the packages locally

Use an x64 Developer PowerShell for Visual Studio with MSVC, CMake, Ninja, and `VCPKG_ROOT` set. Run the commands from the repository root. Substitute the release version for `X.Y.Z` and choose an unused worktree path.

```powershell
git worktree add --detach ../NeneEngine-package-X.Y.Z vX.Y.Z
Set-Location ../NeneEngine-package-X.Y.Z
git -c core.longpaths=true submodule update --init --recursive

cmake --preset x64-relwithdebinfo
cmake --build --preset relwithdebinfo
cmake --build --preset relwithdebinfo-tests
cpack --config out/build/x64-relwithdebinfo/CPackConfig.cmake -C RelWithDebInfo

$expectedSha = git rev-parse --verify 'vX.Y.Z^{commit}'
.\tools\Test-ReleasePackage.ps1 -PackagePath .\out\package\NeneEngine-X.Y.Z-win64.zip `
    -SymbolsPackagePath .\out\package\NeneEngine-X.Y.Z-win64-symbols.zip `
    -ExpectedVersion X.Y.Z -ExpectedSha $expectedSha
```

Run the commands in order and stop at the first failure. CPack writes two ZIPs from the same build to `out/package/`.

- `NeneEngine-X.Y.Z-win64.zip` contains the executable, application DLLs, demo scene configuration and assets.
- `NeneEngine-X.Y.Z-win64-symbols.zip` contains the linker PDBs for `NeneEngine.exe` and the bundled Diligent Direct3D 12 DLL.

Run `python tools/validate_runtime_assets.py` to check the [runtime manifest](../../packaging/runtime-assets.txt) without building the editor. CTest and CPack run the same check. List each file once with a project-relative path starting with `assets/`. Include external model files, shader sources and any existing `.texture.json` files for shipped textures.

The validator follows literal Lua calls to `require`, `nene.world.spawn` and `nene.world.load_level`. Check paths assembled at runtime in the extracted build.

The [package check](../../tools/Test-ReleasePackage.ps1) looks for the required files, including both PDBs, and checks the archive names and executable version. The two copies of `build-info.json` must match, and the SHA must agree with the local tag. The script runs `--smoke-test` and `--crash-test` from the extracted runtime with fresh profiles, then compares the crash report's `buildId` and SHA with the archive metadata.

The package check rejects Microsoft Visual C++ runtime DLLs and the Redistributable installer in either ZIP. On a clean Windows x64 system with DirectX 12 support, install the latest [Microsoft Visual C++ Redistributable (v14, x64)](https://aka.ms/vc14/vc_redist.x64.exe) before repeating the package check. Extract the runtime ZIP into an empty folder and run `NeneEngine.exe`. Check the demo scene as described in the packaged `README.txt`.

## Publish from the tag

After the local checks pass, push `main` and the named tag from the original checkout.

```powershell
git push origin main vX.Y.Z
```

Open the **Windows build and release** run for the tag under **Actions**. Before configuring the build, the workflow checks that the annotated tag points directly to the pushed commit and matches the project version in `CMakeLists.txt`. It then builds `x64-relwithdebinfo`, runs CTest and checks both ZIPs. Pushes to `release/**` build and check both ZIPs without the tag validation or RelWithDebInfo CTest run.

The tag run creates a draft titled `NeneEngine vX.Y.Z`, uploads both ZIPs to **Assets**, and checks their SHA-256 digests. The description includes the `buildId`, full commit SHA, and a link to the run.

If the draft job fails after the build passes, check the error and inspect any existing draft. While the verified artifact is still available, rerun the failed job in the same run. It picks up a matching draft and uploads any missing ZIP. A mismatch in the release details or assets stops the job. If a pushed tag needs a code or package fix, follow the [hotfix process](git-convention.md#hotfixes) and publish a new patch version.

After the tag run succeeds, open the draft under **Releases**. Review the tag, description, and both ZIPs, then select **Publish release**.

## Verify the published release

1. On the release page, check the tag, title, and both ZIP names. For the newest stable release, check the **Latest** label.
2. Download both ZIPs from **Assets**. Compare the `buildId` and full SHA in both copies of `build-info.json` with the release description. Open the Actions link and confirm that the tag run succeeded.
3. Extract the downloaded runtime ZIP into an empty folder on the test machine. Run `NeneEngine.exe` and follow the [packaged README](../../packaging/README.txt.in) to check the demo scene and input. Record the result along with the release link.

## Release notes

Once you've verified the release, use the Git history between tags to see what shipped. Write the notes in English. Lead with the change users will notice first, then list the other features and fixes. If users need to do something before upgrading, put **Upgrade notes** after **What's changed**. Under **Known issues**, describe when a problem occurs and give a workaround if there is one.

Keep the download instructions, system requirements, and build details from the workflow. End with a link comparing the previous release tag to the current one when a previous tag exists.

In this example for `NeneEngine vX.Y.Z`, `vA.B.C` is the previous release tag.

```markdown
You can now create prefabs from the Hierarchy and attach Lua behaviours
from the Inspector.

## What's changed

- Save an entity and its children as a prefab from the Hierarchy.
- Attach Lua behaviours from the Inspector. The picker hides helper modules.
- Script fields refresh in the Inspector after a Lua reload.
- Prefab names with Unicode characters are preserved on Windows.

## Download and run

Requires 64-bit Windows 10 or 11, a DirectX 12 GPU and the Microsoft Visual C++ Redistributable (v14, x64).

1. Install or update the [Visual C++ Redistributable x64](https://aka.ms/vc14/vc_redist.x64.exe) if needed. The ZIP does not include it.
2. Download `NeneEngine-X.Y.Z-win64.zip` from Assets, extract it into an empty folder and run `NeneEngine.exe`.

- Build ID: X.Y.Z-RelWithDebInfo-<short SHA>
- Commit: <full SHA>
- [GitHub Actions run](https://github.com/NeneTech-Ind/NeneEngine/actions/runs/RUN_ID)

[Full changelog](https://github.com/NeneTech-Ind/NeneEngine/compare/vA.B.C...vX.Y.Z)
```
