#!/bin/sh
set -eu
cd -P "$(git rev-parse --show-toplevel)"
: "${UE_ROOT:?Set UE_ROOT to the Unreal Engine 5.9 installation directory}"
export L2UE_REPO="$PWD/Tools/Fixtures"
editor="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
"$editor" "$PWD/L2Remastered.uproject" -unattended -nop4 -nosplash -NullRHI -nosound -NoAnalytics \
    -ExecCmds="Automation RunTests L2Import.Core; Quit" -TestExit="Automation Test Queue Empty" -stdout
