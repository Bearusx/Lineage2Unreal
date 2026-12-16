# Project guide

## Runtime

The game and editor targets under Source build the L2Remastered module. Its Build.cs lists dependencies. Keep editor imports in editor modules so packaged builds stay independent of the import pipeline.

[L2TimeSky.h](../Source/L2Remastered/L2TimeSky.h) defines the actor properties exposed in Details. [L2TimeSky.cpp](../Source/L2Remastered/L2TimeSky.cpp) connects editor preview, clock synchronization and weather to level actors.

- PreviewTime handles editor previews. Test undo and slider changes after modifying it.
- Sync samples local time or advances from the simulation epoch. Defaults are 14:00 and six game seconds per real second. Level overrides take precedence.
- ApplyHour updates environmental state. Cycle uses game time for a weather sequence with a default duration of 30 real minutes. Test fixed weather and Cycle independently.
- Rain particles and audio use explicit StylizedWeather paths in the constructor. Search C++ references before moving packages.

## Editor tools

[Tools/L2Import](../Tools/L2Import) holds a source snapshot. Run the setup script in the setup guide to copy it into Plugins/L2Import. The working plugin is ignored so an existing external pipeline link stays intact. The script never overwrites it. After a snapshot change, compare the two trees and sync the descriptor and Source manually with the editor closed. Commit changes under Tools. The upstream pipeline and raw inputs are separate.

Core reads manifests and validates paths. Assets builds packages. World handles terrain and placements. Commandlet exposes batch operations. Keep Interchange and Niagara enabled. In the editor Automation window filter for L2Import, run the relevant group and record results including L2Import.Core.Smoke.

## Content map

| Location under Content | Responsibility |
| --- | --- |
| L2/Maps | L2World and its HLOD layers |
| L2/World | Landscape and tile data |
| L2/Environment | Buildings, bridges, doors, landmarks, field decoration, nature, props and sky |
| L2/Characters, L2/FX, L2/Materials, L2/Physics | Shared resources by discipline |
| __ExternalActors__, __ExternalObjects__ | World Partition packages managed by Unreal |

Keep new project assets under L2. Use existing category names and PascalCase subfolders. Use type prefixes such as SM_StoneBridge_01, M_Stone, MI_Stone_Wet, T_Stone_D and BP_WeatherZone. Preserve importer-generated names. Review Environment/_Unsorted in small batches with the import mapping open.

For new C++ features group related files by feature, match class and file names without Unreal type prefixes, and keep public headers small. Add Public and Private boundaries when sharing across modules. Document any serialized property rename or migration.
