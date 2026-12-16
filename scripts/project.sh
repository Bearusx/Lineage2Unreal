#!/bin/sh
# Run with Git Bash on Windows or a POSIX shell on macOS and Linux.
set -eu
cd -P "$(dirname "$0")/.."
case "${1:-}" in
  setup)
    sh scripts/setup-git.sh
    git lfs pull
    git lfs fsck
    sh scripts/setup-plugin.sh
    exit 0 ;;
  build|test) ;;
  *) echo "Usage: sh scripts/project.sh setup|build|test" >&2; exit 2 ;;
esac
: "${UE_ROOT:?Set UE_ROOT to the Unreal Engine 5.9 installation directory}"
project="$PWD/Lineage2Unreal.uproject"
export L2UE_REPO="$PWD/Tools/Fixtures"
case "$(uname -s)" in
  MINGW*|MSYS*)
    platform=Win64
    engine="$(cygpath -u "$UE_ROOT")/Engine"
    build="$engine/Build/BatchFiles/Build.bat"
    editor="$engine/Binaries/Win64/UnrealEditor-Cmd.exe"
    project=$(cygpath -m "$project")
    L2UE_REPO=$(cygpath -m "$L2UE_REPO")
    export MSYS2_ARG_CONV_EXCL='*' ;;
  Linux)
    platform=Linux
    build="$UE_ROOT/Engine/Build/BatchFiles/Linux/Build.sh"
    editor="$UE_ROOT/Engine/Binaries/Linux/UnrealEditor" ;;
  Darwin)
    platform=Mac
    build="$UE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh"
    editor="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" ;;
  *) echo "Unsupported host. See docs/setup.md." >&2; exit 2 ;;
esac
if [ "$1" = build ]; then
    shift
    "$build" Lineage2UnrealEditor "$platform" Development "-Project=$project" -WaitMutex "$@"
else
    "$editor" "$project" -unattended -nop4 -nosplash -NullRHI -nosound -NoAnalytics \
        -ExecCmds="Automation RunTests L2Import.Core; Quit" -TestExit="Automation Test Queue Empty" -stdout
fi
