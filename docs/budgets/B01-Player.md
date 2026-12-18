# Talking Island player preview

Open L2World and press Play. The local pawn starts at the village well near Roxxy. The mode applies to maps beginning with L2World. The standalone preview uses the name Adventurer until a display name is supplied. NPC display tags use the local aCis snapshot.

| Input | Action |
| --- | --- |
| Left click or hold | Choose a walkable point or update the destination |
| Right drag | Orbit and hide the pointer during rotation |
| Short right click | Reset the view behind the character within 200 ms |
| Both buttons | Move along the camera heading |
| Wheel | Zoom by 80 cm per notch |
| WASD, Shift | Override the route, hold Shift to walk |
| R | Cycle all 14 body variants |
| B, V | Toggle the first armor preview or advance through four-piece groups |
| T, Space | Cycle weapon stance or preview the corresponding attack |
| G, N | Cycle social actions or toggle nameplates |

## Preview commands

Use the console during Play. Body indices 0 through 13 are male then female for human fighter, human mystic, elf, dark elf, orc fighter, orc mystic and dwarf. For example, `L2Body 7` selects the female dark elf. `L2Action social_bow` plays the named sequence on the current rig. The generated list is in Saved/Players/animations.csv.

`L2Weapon 0` selects unarmed. Values 1 through 6 select sword and shield, two-handed, bow, pole, dual and dagger. `L2Item lineageweapons/broad_sword_m00_wp 0` overrides the current right weapon. Slots 1 and 2 address the left weapon and shield. Select the corresponding stance first. The list is in Content/L2/PlayerData/Items.tsv. `L2Outfit 3` previews mesh group 003 if available for the current body. Group zero restores the base outfit. The groups in Outfits.tsv use upper body, lower body, gloves and boots. They are visual combinations. Server inventory, class restrictions, combat and dialogue remain separate work.

## What was measured

The local Classic 166 User.ini supplies the mouse bindings, short click limit, auto tracking speed 0.6, camera FOV 50 degrees, pitch −2700 in Unreal rotation units, distance 230 and wheel increment 20. The latter two use 4 cm per client unit. The preview uses a 120–1920 cm spring arm range with collision and an estimated conversion for drag sensitivity. Exact mouse feel, cursor state changes and camera transitions require comparison with a running original client. The gold pointer comes from NWindow cursor resource 105. The destination effect combines ballstyle and point_shine from LineageEffectsTexturesCha with a projected ring. Its original emitter assignment remains unverified.

Route finding reads four local aCis region files. The 64 cm cells carry directional edge permissions and multiple floors. The preview checks both sides of crossings, both routes through each diagonal, and uses the observed island height offset to choose endpoint layers. It limits searches to 8,192 iterations and clicks to 160 metres. Live server validation, dynamic door changes and long routes are outside this preview.

All 77 local lights retain illumination. Four sets of disjoint attenuation spheres limit shadow overlap. The Mac profile uses conventional shadows after a separate VSM marking queue warning persisted with the overlap fix alone. Other platforms retain the project renderer settings. Run Tools/Players/world.py after a fresh map import, adding -ApplyIsland to save the tags and light settings.

## Verification and limits

Build Lineage2UnrealEditor and launch the project with `/Game/L2/Maps/L2World -game -IslandSmokeTest -RenderOffscreen -windowed -ResX=1080 -ResY=720 -stdout`. Redirect output to Saved/Players/game.log. The test sends a screen coordinate through the gameplay hit test, logs destination error, exercises body changes and equipment, captures images and quits. Run Tools/Players/verify.py to check the saved asset paths and results. The automated test bypasses physical mouse events.

The asset index includes shared accessories and alternate meshes. Single-texture Classic equipment references fill missing skins. Other defaults use filename matching and a single preview texture across slots. Verify layered shaders and each outfit against gameplay before treating those matches as final. The female dark elf base boots use a nearby texture variant. The Gracia soldier shield has an invalid source translation and is excluded from selectable gear. The 16 Lind cutter auxiliary sequences have no matching 25-bone weapon rig in the exported package. The male fighter's two damaged sm_move variants borrow only invalid values from the same-length base animation. No source client or server files are edited by the preview.

## Movement and live server status

The preview reads local geodata directly. It does not build a Recast NavMesh or send movement requests to aCis. A click first checks the straight segment from the actual feet to the hit point. Each crossed cell boundary must allow traversal on the correct height layer. Obstructed routes use A* and skip intermediate points only after checking the segment. Held clicks refresh every 80 ms. The camera follows position while preserving the chosen orbit angle. A short right click explicitly resets it. This intentionally overrides the automatic tracking in the English and Russian Classic profiles.

The local editor preview cannot activate an aCis region. B01Snapshot records spawn locations once, and place.py assigns idle animations. In the local server source, WorldRegion tracks player presence and Npc registers AI on spawn for an active region, a no-sleep template or an NPC outside its territory. Starting the server alone leaves the Unreal snapshot unchanged. Live integration needs an authenticated character in the region, actor mapping by runtime object ID, server movement and stop events, spawn and despawn events, and walk or run playback. Validate against a roaming creature and a stationary merchant separately. Do not force all server regions awake.

## Local generation and verification

With local exports in Saved/Players/raw, run meshes.py via Unreal Python. Run equipment.py with the unpacked client directory as its argument, then skins.py in Unreal. Run profiles.py and clips.py locally, then launch the editor commandlet with `-run=L2Clips`. Import marker.py in Unreal after staging the two local marker textures. The preview needs the NPC material masters, scale survey, local geodata, cursor and character packages. Without the body or weapon tables the mode falls back to the default pawn.

The test checks yaw through a village click and verifies active bow playback. The Draconic Bow is the reference rig for the 42 bow clips. The preview pairs actions by body and synchronizes their duration. The local run covered 6,017 meshes, 3,890 preview skins, 6,190 clips and all 14 body variants. Unresolved slots and incomplete rigs remain outside that coverage.

On Mac, TEDS.Enable=0 bypasses an editor startup assertion in the UE 5.9 TedsCore RemoveColumns and MassEntity shared mutex path. This disables editor features that depend on experimental Editor Data Storage. Retest without that setting after an engine update. The workaround leaves the engine installation unchanged.
