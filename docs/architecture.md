# Project guide

## Runtime

The game and editor targets under Source build the L2Remastered module. Its Build.cs lists dependencies. Keep editor imports in editor modules so packaged builds stay independent of the import pipeline.

[L2TimeSky.h](../Source/L2Remastered/L2TimeSky.h) defines the actor properties exposed in Details. [L2TimeSky.cpp](../Source/L2Remastered/L2TimeSky.cpp) connects editor preview, clock synchronization and weather to level actors.

- PreviewTime handles editor previews. Test undo and slider changes after modifying it.
- Sync samples local time or advances from the simulation epoch. Defaults are 14:00 and six game seconds per real second. Level overrides take precedence.
- ApplyHour updates environmental state. Cycle uses game time for a weather sequence with a default duration of 30 real minutes. Test fixed weather and Cycle independently.
- Rain particles and audio use explicit StylizedWeather paths in the constructor. Search C++ references before moving packages.

## Wind and fire

Enable Realtime in the level viewport. On the time actor, open **L2 Preview** and vary **Wind Strength** from 0 to 3. At 0, tree motion stops while the client flame animation continues. Wind Direction runs from world +X at 0 degrees toward +Y at 90 degrees. Weather increases the strength up to the same cap of 3.

The time actor writes direction and strength to `MPC_L2_Wind`. Vegetation materials use the mesh height to keep the base still.

The source mesh `FX_E_S.Flameset.Default_Flame01` contains a flat flame and a separate glow plane. [L2FlameVolume.cpp](../Tools/L2Import/Source/L2ImportWorld/Private/L2FlameVolume.cpp) uses the imported client texture `T_de_fire_0000` directly. Its 16 frames play at 30 fps. Two perpendicular projections of the same frame define the fire inside an upright cube. The shader wraps the client glow texture `T_de_fire_glow` around that volume, uses scene depth to stop at the holder and reads wind from `MPC_L2_Wind`. This client mesh has no separate smoke emitter. The client mesh remains available in Content.

When changing the volume shader, update both `L2.Volume` version strings, build the editor target, then run UnrealEditor-Cmd with the project file and `-run=L2ImportWorld -FlamesOnly -AllowCommandletRendering -RenderOffscreen -unattended`. This refreshes the two shared materials. Changing component dimensions also requires updating the placements. Compare the front and edge-on views of a wall torch, an outdoor stand and the central brazier on tile 17_25.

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
