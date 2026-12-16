# Known issues and verification gaps

| Symptom or gap | What to do |
| --- | --- |
| Unreal opens the template or an empty scene | Open L2World explicitly and load cells in World Partition. |
| Old shortcuts refer to L2Remastered.uproject | Open Lineage2Unreal.uproject and regenerate IDE files. The internal L2Remastered module is intentional. Serialized assets and editor tools reference /Script/L2Remastered. |
| Editor plugin missing or stale | Follow [setup](setup.md). Compare an existing plugin with Tools/L2Import before syncing local changes. |
| Core tests pass without exercising real data | Some tests need L2UE_WORKSPACE and external inputs. Record missing coverage separately. |
| Missing weather effects | Check Git LFS and the StylizedWeather references in L2TimeSky.cpp before saving affected assets. |
| Native Windows and Linux validation outstanding | Share the toolchain version and first build error with machine paths removed. |
| Release permissions unresolved | Keep the development checkout private. Track individual dependencies in the [inventory](assets.md). |
