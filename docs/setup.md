# Developer setup

Use Unreal Engine 5.9 with C++ support, Git LFS and an account with access to this private project. The table shows the intended desktop development environments. Native build and core test verification so far covers macOS only.

| Host | Tools | Editor target | Graphics |
| --- | --- | --- | --- |
| Windows | Git for Windows including Git Bash, Visual Studio with Game development with C++ and Windows SDK | Win64 | DirectX 12, SM6 |
| Linux | Git, POSIX shell and matching Unreal Linux toolchain | Linux | Vulkan SM6 |
| macOS | Git, Xcode and command line tools | Mac | Metal SM6 |

Choose the compiler version supported by your engine installation. Windows users should start in **Git Bash**, preferably in a short checkout parent such as `/c/dev` to leave space for generated paths. On Linux and Mac use Terminal. Match file and include capitalization exactly.

## Clone and prepare

The first checkout downloads several GB. Run setup in each new clone before opening Unreal.

```sh
git lfs install
git clone --branch develop https://github.com/Bearusx/Lineage2Unreal.git
cd Lineage2Unreal
sh scripts/project.sh setup
```

Setup verifies LFS objects, installs a repository-local Git filter to omit the Android File Server token from DefaultEngine.ini and copies the editor plugin into place. Review staged configuration before committing. See [plugin updates](architecture.md#editor-tools) for existing installations.

## Build and test

Set UE_ROOT in your current shell to the folder containing Engine. Choose the example for your platform and adjust the path to your actual install.

```sh
# Windows in Git Bash
export UE_ROOT="C:/Program Files/Epic Games/UE_5.9"
# Linux
export UE_ROOT="$HOME/UnrealEngine-5.9"
# macOS
export UE_ROOT="/Users/Shared/Epic Games/UE_5.9"
```

Run the same two commands on each host. Close the editor before rebuilding.

```sh
sh scripts/project.sh build
sh scripts/project.sh test
```

On Windows you can also right-click Lineage2Unreal.uproject, generate Visual Studio project files, open the solution and build Development Editor for Win64. If using the editor Automation window directly, set L2UE_REPO to the absolute Tools/Fixtures directory before launching the editor and select L2Import.Core.

Open Lineage2Unreal.uproject with 5.9. Keep Cascade enabled. Open Content/L2/Maps/L2World explicitly. If the scene appears empty, select the area in the World Partition editor and load the selected cells.

## Verify the checkout

1. Inspect Output Log for missing packages or modules. If an asset is a small text pointer, close the editor and repeat the LFS commands. Check repository access if downloads fail.
2. Select the L2TimeSky actor if present. Preview 6, 12 and 18 under L2 Preview. Confirm lighting changes. Compare Clear and Rain.
3. Start Play in Editor. Check the clock advances and listen for rain. Stop play and revert temporary preview edits.
4. Run git status --short and investigate unexpected modified packages before starting work.

Report failures with engine build, OS, map, reproduction steps and a redacted excerpt from Saved/Logs. Keep full logs local.

## Importer regression tests

The test runner sets L2UE_REPO to Tools/Fixtures so the report test can compare serialized output to the pipeline example.

Look for TEST COMPLETE with exit code 0. The baseline has 17 core tests. Tests that require external world inputs may skip their data checks when those inputs are absent. Review the log for warnings. The headless suite does not verify graphics, audio or gameplay.

If a clean Mac build reports a missing shared PCH, use a physical path (cd -P) and retry the build command with -NoUBA.
