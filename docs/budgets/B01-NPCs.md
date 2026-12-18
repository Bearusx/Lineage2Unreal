# Talking Island NPC and scale checks

The local L2World preview uses a snapshot of 572 actors from 88 active aCis IDs. The server owns spawn identity, position and equipment. Client name and title narrow the visual matches. Repeated names use role and appearance filters in catalog.py. The client keys join client tables only. Review the filtered variants against gameplay captures, especially the guild agent skin. One inactive servitor has no client mesh. No original data files are needed in Git.

The editor reload validated 571 idle animations, one static monument, 220 attachments, material texture parameters, server XY and floor support. Actor origins snap to geometry independently of the server Z. The visual preview has collision disabled. AI, interactions, live movement and respawn remain separate work.

## Scale contract

Use 4 cm per L2 unit. Terrain quads span 512 cm and tile centres are 131,072 cm apart. The imported static meshes already include this conversion. Keep each placement's signed source scale. NPC skeletal meshes use a uniform factor of four on the actor. Gear inherits it from the socket. Applying the factor twice would make equipment oversized.

The audit checks four BSP centres in XY, ten landscape transforms for scale, 2,035 active scenery transforms for position and scale, and mesh dimensions for scenery, NPCs and gear. Empty glTF sections have zero vertices and do not contribute to bounds. Tolerances are 0.1 cm for dimensions and locations and 0.0001 for scale. Bind pose bounds include accessories. A collision capsule alone cannot establish visual height.

The local player table covers 89 class IDs and two sexes. Measurements combine the base body pieces with available default head and hair parts. The half-height convention follows the pipeline world-scale survey. A male human fighter measures 178.48 cm with a capsule radius of 36 cm and half-height of 92 cm. The future pawn should keep unit actor scale, set the capsule in cm, and apply mesh conversion only once. Movement rates come from the server templates before modifiers.

All 13 unique capsules passed vertical Pawn sweeps at 572 sampled locations each. Checks reject initial penetration, missing support, normals below 0.707 Z and floor differences above 24 cm. These are local support checks. Travel through doors, moving collision, server reconciliation and camera perspective need a playable pawn.

## Repeat the audit

With the local snapshot and import manifests in Saved/NPC, run Tools/NPCs/scale_source.py with the pipeline and gameserver directories as positional arguments. Run Tools/NPCs/scale_probe.py via UnrealEditor-Cmd with the project, -run=pythonscript, -script pointing to its absolute path, -nullrhi and -unattended. After success run Tools/NPCs/report.py using Python 3.10 or later. The report writes players.csv, scenery.csv, identity.csv, roster.csv and scale_issues.json under Saved/NPC. The probe loads L2World without saving it.
