# Contributing to Lineage 2 Unreal

Start with [setup](docs/setup.md) and the [project guide](docs/architecture.md). Work within the private repository. Check the [asset inventory](docs/assets.md) before adding dependencies.

1. Open or claim an issue describing the expected result and how to verify it. Identify affected maps, cells and binary assets. Coordinate overlapping edits before opening the editor.
2. Branch from the latest develop. Reserve main for reviewed snapshots.

```sh
git switch develop
git pull --ff-only
git switch -c feature/sky-preview
```

3. Keep one task per branch. Use fix/ or docs/ where appropriate. Move assets through the Content Browser, inspect references and fix redirectors. Include affected external actor files. Avoid bulk resaves.
4. Build the editor for code changes. Run the relevant checks in [setup](docs/setup.md). For world edits, reload the map and check adjacent cells. Record any skipped tests.
5. Stage specific paths. Review git diff --cached --stat and git diff --cached -- Config. Exclude credentials, local paths and generated files. Check new binary packages with git lfs status.
6. Commit with an action and scope, push with git push -u origin HEAD and open a pull request into develop. Include the issue, test results and before/after screenshots for visual changes.

If two people edit the same binary package, agree on a base version and reapply the other edit in Unreal. Verify the combined result together.

Good first tasks include reproducing setup on a clean machine, documenting a map region, or adding a focused manifest regression test.
