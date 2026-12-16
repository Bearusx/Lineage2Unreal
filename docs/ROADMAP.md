# Roadmap

The first two milestones describe the existing development tools. Later milestones are proposed targets. No release date is set.

## Complete

- **01 · Mac editor baseline.** Build Lineage2UnrealEditor from a clean source snapshot. Run L2Import.Core using the bundled report fixture. See [setup](setup.md).
- **02 · Editor import modules.** Core reads manifests, Assets creates packages, World places terrain and objects, and Commandlet exposes batch operations. The upstream conversion pipeline remains external.

## In progress

- **03 · Talking Island.** Pick adjacent cells in L2World. Record coordinates, check terrain edges, collision and object placement, unload and reload both cells, then compare screenshots. Close this milestone when the test route is repeatable and blocking placement defects are resolved.
- **04 · Atmosphere.** Verify time preview, weather transitions and rain audio on that route. Use Wind Strength and Wind Direction under L2 Preview to check foliage and torch movement. Verify that zero wind leaves foliage still and the flame animation continues.

## Next

- **05 · Desktop verification.** Start with Windows, then Linux. Record the OS, compiler, GPU, editor build, test results and a map screenshot for each. Update the support table after native verification.
- **06 · Public contributor build.** Review the license scope and asset provenance, replace restricted dependencies, include a small original test scene and sample input, and verify a fresh clone without private history or external tools. Have a new contributor reproduce setup before announcing availability.

When a milestone changes, update the README summary and [known issues](KNOWN_ISSUES.md) in the same pull request.
