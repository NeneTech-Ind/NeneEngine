# Release Convention

The release maintainer builds and checks the Windows x64 runtime and symbols packages before publishing both on GitHub.

## Prepare the release

Follow the [Git conventions for releases](git-convention.md#releases) to check the release branch, bump the version in the root `CMakeLists.txt`, merge into `main`, and create the annotated `vX.Y.Z` tag. For a hotfix, follow the [hotfix steps](git-convention.md#hotfixes) to prepare the merge and tag.

Build and test both packages from the local tag before pushing `main` and the tag. Use the same version in CMake (`X.Y.Z`), in the tag (`vX.Y.Z`), and in both ZIP names.

## Build and test the packages

Use an x64 Developer PowerShell for Visual Studio with MSVC, CMake, Ninja, and `VCPKG_ROOT` set. Run the commands from the repository root. Substitute the release version for `X.Y.Z` and choose an unused worktree path.

```powershell
git worktree add --detach ../NeneEngine-package-X.Y.Z vX.Y.Z
Set-Location ../NeneEngine-package-X.Y.Z
git -c core.longpaths=true submodule update --init --recursive

cmake --preset x64-relwithdebinfo
cmake --build out/build/x64-relwithdebinfo --config RelWithDebInfo
cpack --config out/build/x64-relwithdebinfo/CPackConfig.cmake -C RelWithDebInfo

.\tools\Test-ReleasePackage.ps1 -PackagePath .\out\package\NeneEngine-X.Y.Z-win64.zip `
    -SymbolsPackagePath .\out\package\NeneEngine-X.Y.Z-win64-symbols.zip -ExpectedVersion X.Y.Z
```

Run the commands in order and stop at the first failure. CPack writes two ZIPs from the same build to `out/package/`.

- `NeneEngine-X.Y.Z-win64.zip` contains the executable, runtime DLLs, and demo scene configuration and assets.
- `NeneEngine-X.Y.Z-win64-symbols.zip` contains the linker PDBs for `NeneEngine.exe` and the bundled Diligent Direct3D 12 DLL.

The [package check](../../tools/Test-ReleasePackage.ps1) compares the versions in the ZIP names and looks for both PDBs in the symbols ZIP. It unpacks the runtime ZIP to a temporary directory and verifies the required files and executable version before running `NeneEngine.exe --smoke-test` with a fresh profile.

Repeat the package check on a clean Windows x64 system with DirectX 12 support and without the Microsoft Visual C++ Redistributable. On that system, unpack the same runtime ZIP into an empty folder and run `NeneEngine.exe` from that folder. Check that the editor opens the demo scene, then try the main change in the release. If both checks pass, keep the ZIPs together for upload and push `main` and the tag from the original checkout.

## Draft the GitHub release

Once the tag is on GitHub, open **Releases → Draft a new release**. Select the existing `vX.Y.Z` tag and enter `NeneEngine vX.Y.Z` as the title. Upload both tested ZIPs to **Assets**.

Write the description in English. Open with the main user-visible change, then list the features and fixes that readers will notice. Use the Git history between tags to check what shipped. If users need to take action before upgrading, add **Upgrade notes** after **What's changed**. Include **Known issues** when readers need to know when a problem occurs and how to work around it, if a workaround is available.

In **Download and run**, name the Windows ZIP from **Assets** so readers can find it alongside GitHub's source archives. Take the system requirements from the [packaged README](../../packaging/README.txt.in). End with a link comparing the previous release tag to the current one when a previous tag exists.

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

Download `NeneEngine-X.Y.Z-win64.zip` from Assets, extract it, and run
`NeneEngine.exe`. Requires 64-bit Windows 10 or 11 and a DirectX 12 GPU.

[Full changelog](https://github.com/NeneTech-Ind/NeneEngine/compare/vA.B.C...vX.Y.Z)
```

## Publish the release

Before choosing **Publish release**, check that the tag, title, and both uploaded ZIPs show the same version. Review the description and open its links. For the newest stable version, check that GitHub will mark it as **Latest**. [GitHub release settings](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository)

After publishing, verify both uploads by downloading the ZIPs from the release page. If a shipped build needs a code or package fix, follow the [hotfix process](git-convention.md#hotfixes) and publish a new patch version.
