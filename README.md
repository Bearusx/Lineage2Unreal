# Lineage 2 Unreal

**Unreal Engine 5.9 · C++ · World Partition**
[Developer setup](docs/setup.md) · [Roadmap](docs/ROADMAP.md) · [Known issues](docs/KNOWN_ISSUES.md) · [Contribute](CONTRIBUTING.md) · [Discord](https://discord.gg/Vp7FtxZcq)

Lineage 2 Unreal is an independent fan project exploring how to bring the landscapes of Lineage II into Unreal Engine. Our first test area is **Talking Island**. We use it to check how terrain, buildings, foliage and lighting fit together as the world streams in.

> [!IMPORTANT]
> This is a private development build. We plan to open the project to contributors in stages. The current checkout contains imported content and third-party packs under review. Please keep it private. This project is independent of NCSOFT and has no official endorsement.

## Where we are

**2 milestones complete · 2 in progress · 2 planned**

| Milestone | Status | What you can inspect |
| --- | --- | --- |
| 01 · Editor build | ✅ Complete | Build the Mac editor target and run the core automation suite |
| 02 · Import tools | ✅ Complete | Parse manifests, build assets and place world objects from normalized inputs |
| 03 · Talking Island | 🟡 In progress | Load L2World cells and inspect terrain, architecture and foliage |
| 04 · Atmosphere | 🟡 In progress | Preview sunrise, sunset, cloud cover, rain and thunderstorms |
| 05 · Desktop verification | ⬜ Planned | Reproduce the build and scene checks on Windows and Linux |
| 06 · Public contributor build | ⬜ Planned | Assemble a clean checkout with approved assets and sample inputs |

These milestones cover the world editor prototype. A playable multiplayer client, combat, quests and server integration are outside the current build.

## First visit to Talking Island

1. Follow the [setup guide](docs/setup.md) for Windows, Linux or macOS. Git LFS is required.
2. Open **Lineage2Unreal.uproject** and select **Content → L2 → Maps → L2World**. Load a small area in the World Partition editor.
3. Select the time and weather actor. Compare the same view at 06:00, 12:00 and 18:00. Switch from Clear to Rain and check the lighting, particles and audio.

## How we work

We coordinate map cells before editing, branch from `develop` and review focused pull requests. Reviewed snapshots land on `main`. See the [code and content map](docs/architecture.md) and [contribution workflow](CONTRIBUTING.md).

| If you know… | A useful first contribution |
| --- | --- |
| Windows or Linux builds | Record a clean build with compiler version, engine build and test output |
| World Partition | Document one visible terrain seam with cell coordinates and two screenshots |
| Unreal C++ | Add a regression test for malformed import data |
| Environment art | Compare foliage scale and shading at noon and dusk in the same cell |

[Report a bug](https://github.com/Bearusx/Lineage2Unreal/issues/new) with platform, steps, expected result and a redacted log excerpt. For access questions, join [Discord](https://discord.gg/Vp7FtxZcq) and introduce yourself in **#general**. The current invitation expires 15 January 2027.

## Credits and release scope

Built with Unreal Engine by Epic Games. Lineage II belongs to NCSOFT. The repository includes a [GPL v3 license file](LICENSE). See the [asset inventory](docs/assets.md) for separate engine, imported content and third-party review before redistribution.
