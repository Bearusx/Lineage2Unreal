# Developer setup

Install Unreal Engine 5.9 with C++ support, Git, Git LFS and the compiler supported by your engine installation (Xcode on macOS or Visual Studio with Game development with C++ on Windows). Confirm your GitHub account has repository access.

Run these commands in Terminal or Git Bash. The first checkout downloads several GB.

```sh
git lfs install
git clone https://github.com/Bearusx/Lineage2Unreal.git
cd Lineage2Unreal
sh scripts/setup-git.sh
git switch develop
git lfs pull
git lfs fsck
sh scripts/setup-plugin.sh
```

The setup script installs a repository-local Git filter to omit the Android File Server token from DefaultEngine.ini. Run it in every clone before editing settings. Review staged configuration before committing.

## Build the editor

Generate project files from L2Remastered.uproject using the Unreal project services menu. Build L2RemasteredEditor in Development for your platform. Alternatively, on macOS set UE_ROOT to your engine installation and run from the repository root.

```sh
"$UE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh" L2RemasteredEditor Mac Development -Project="$PWD/L2Remastered.uproject" -WaitMutex
```

Open L2Remastered.uproject with 5.9. Keep Cascade enabled. Open Content/L2/Maps/L2World explicitly. If the scene appears empty, select the area in the World Partition editor and load the selected cells.

## Verify the checkout

1. Inspect Output Log for missing packages or modules. If an asset is a small text pointer, close the editor and repeat the LFS commands. Check repository access if downloads fail.
2. Select the L2TimeSky actor if present. Preview 6, 12 and 18 under L2 Preview. Confirm lighting changes. Compare Clear and Rain.
3. Start Play in Editor. Check the clock advances and listen for rain. Stop play and revert temporary preview edits.
4. Run git status --short and investigate unexpected modified packages before starting work.

Report failures with engine build, OS, map, reproduction steps and a redacted excerpt from Saved/Logs. Keep full logs local.

## Importer regression tests

After building on macOS, export UE_ROOT and run `sh scripts/test-core-mac.sh` from the checkout. The runner sets L2UE_REPO to Tools/Fixtures so the report test can compare serialized output to the pipeline example. On other platforms set that variable to the absolute Tools/Fixtures directory before launching the editor and run L2Import.Core from Automation.

Look for TEST COMPLETE with exit code 0. The baseline has 17 core tests. Tests that require external world inputs may skip their data checks when those inputs are absent. Review the log for warnings. The headless suite does not verify graphics, audio or gameplay.

If a clean Mac build reports a missing shared PCH, use a physical path (cd -P) and retry the build command with -NoUBA.
