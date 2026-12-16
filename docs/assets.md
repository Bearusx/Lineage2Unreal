# Asset inventory and release review

This inventory records working dependencies. Redistribution permissions are unverified.

| Path | Review before sharing |
| --- | --- |
| Content/L2 and external actor packages | Trace each imported or original asset to its source and check referenced packages |
| Content/StylizedWeather | Verify rain particle and sound dependencies in L2TimeSky |
| Content/GoodSkyV3 | Check sky references and pack terms |
| Content/Rain_Forest and Content/PC3D_Kentucky_Bluegrass_v13 | Check foliage, materials, map dependencies and pack terms |
| Tools/L2Import | Review private pipeline code separately from game code |

For every addition record the author, source link, version, permitted audience, proof of permission and dependent maps in the private issue. Keep receipts and personal information outside Git.

Before inviting contributors, verify their access to required packs. Before public release, review the repository license alongside engine and third-party terms. Prepare a clean public export with approved files and placeholders for excluded packages. Check history and LFS objects for restricted files and secrets. Build from a fresh clone and test L2World before publication.

Some Rain_Forest and StylizedWeather packages contain upstream Windows import paths. Review and clear source metadata in Unreal before any public export.
