# 07. Art pack and graphics replacement

## Principle

The **stable key** of a replaceable asset comes from the original data. `assets::Resolver` checks the art pack first and falls back to the player's installation. The mm6r package excludes the original game data. [The package checker](../../scripts/check_package.py) flags known game file extensions and LOD and Smacker signatures.

### Skinned actors

With `Models3D=1`, a nearby actor keeps one mesh in its standing frame's coordinates. The renderer picks the standing group for the bind pose even when the current action has a different scale. Each vertex follows up to two joints. The forward axis is +X, the vertical axis +Z. Standing, walking, melee, ranged, hit, dying, dead and fidget use the game's pose and local time. Death ends at the held dead pose. Shadows and reflections use the same transforms as the main view. This changes neither the simulation nor the saved state.

The engine looks up names from the optional [creature catalogue](../../ui/models/creatures.json) in the local game data to identify standing frame groups. For each of the 14 creature families, [the registry](../../src/assets/actor_models.h) pairs a procedural mesh builder with its own skeletal animation code. A name's position in its list selects the variant. The standing sprite supplies the reference height.

The renderer builds human figures for street residents listed in the rules. For actors without a dedicated model, it estimates a volume from the available sprite views and binds a skeleton according to body proportions. This is approximate, especially for joined limbs or a single view. If no usable mesh can be built, the sprite remains.

Residents use a twenty-bit face code derived from their place in the map and their home position, independently of the camera and animation. Four settings for each of ten proportions give 1,048,576 combinations. These control the jaw, chin, cheeks, nose length, projection and width, spacing and opening of the eyes, mouth width and brow arch. The skin, hair and iris colours do not count towards the total. The renderer builds the head and its atlas on demand. Different codes can look similar at gameplay distance.

The two sheets in `ui/images/`, `resident_faces.png` and `resident_faces_extra.png`, each contain eight portraits in a 4 × 2 grid. The renderer picks a portrait from the row for the resident’s body type and fits it to facial landmarks. Each portrait on the second sheet has its own eye, nose and lip coordinates.

The macOS package requires both sheets. The app reads them from `mm6r.app/Contents/Resources/ui/images/`. If only one sheet loads, the renderer uses it for all residents. If neither loads, it paints the skin procedurally. Facial proportions and animation stay the same.

The renderer builds the eyes, eyelids and lower jaw as movable geometry. The face code sets the blink timing. During conversation the [speech animation](../../src/assets/actor_speech.cpp) moves the jaw, head and hands.

`SculptedHeads=1` in `[mm6r]` gives residents the fitted anatomical head described below. It needs `Models3D=1` and a restart, and is off by default. If `ui/models/resident_head.json` is missing or damaged, the log says so and the generated heads stay. Gameplay and saves do not change.

The face code also sets the breadth, height and depth of the skull, the slope of the forehead, the bridge of the nose and the length of the chin. [Women have five haircuts and men six](../../src/assets/actor_haircut.inc), including receding and shaved ones. Older men choose from three. Each cut is a closed sheet of hair that follows the comb, with separate locks over it. Hair drawn back has its roots at the hairline, so only a fringe hangs over the forehead. The roots are also painted on the skin and thin out at the temples and the nape. In fair hair the skin shows through them. Stubble is painted, and so is the mass of a full beard. Only along the edge of the jaw does a full beard add tufts of the same colour, which move with the jaw and end just below it. Under a helmet or hood the hair lies flat and the skull stays close to the average size.

A full fitted head has a 1024 × 1024 sheet of about 5.3 MiB with its mip levels. It goes to the eight nearest residents. One or two slightly farther away may keep theirs, so that heads do not change with every step, but there are never more than ten. The person you talk to has one in any case. The rest use the same mesh, simplified, with a smaller sheet. Models unused for a few frames are released when the total exceeds 96 MiB.

The Windows visual test draws the same people with both heads at the same time, distance and viewing angle. The `sculpt-` files in the `mm6r-views` artifact show the fitted head. The test also draws a crowd of twelve and checks the limits above.

[`resident_head.json`](../../ui/models/resident_head.json) is derived from the [MakeHuman neutral mesh](https://github.com/makehumancommunity/mpfb2/blob/113dd36d0fc07068651ce4a9b12e9afd437e0f8e/src/mpfb/data/3dobjs/base.obj) (Data Collection AB, Joel Palmius and Jonas Hauquier, [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)). It retains the body quads above the neck cut at source Y = 6.08. The positions are rescaled to thousandths of standing height, with X forward and Z up, and fitted to the eyes and jaw of the resident rig. Only the 4,225 positions and 4,200 quads are used. The loader traces the 48 edges at the cut and checks their winding. The skin on either side of the seam uses separate texture coordinates and identical positions, normals and joint weights.

The eyelids follow the curve of each cornea. The neck follows the head under the chin and widens toward the collarbones. The garment, shoulder strap, cuffs and fingers use the posed body as their reference. In conversation a hand can turn over, catch a drop and lower again without resetting the wrist between replies.

For genies, [the mesh builder](../../src/assets/actor_elemental.cpp) fits both shoulders into openings in the chest. Edge positions, normals and joint weights agree along the seam. Three groups of fingers open during a cast. The smoke under the sash follows the waist during a turn.

For residents, spiders and rats the gait follows distance at the game's current speed and scale. A stop, a slow spell or a size change preserves the phase of the planted foot. The pose clock remains available to the original sprites. If a particular action has no frame group, the rig keeps the action and uses the standing group as a fallback.

The catalogue assigns clothing independently of the face code. Within each of its 17 outfit groups, the list position selects one of three variants. The renderer fits clothing, armour and equipment to the figure and binds them to its skeleton. `ui/images/resident_fabrics.png` supplies hair, leather, linen and brocade detail.

Vertices on the face, ears and neck carry `ActorMaterial::Skin`. Hair layers use `ActorMaterial::Hair`. The shader produces an elongated GGX highlight on hair without an extra texture.

The corneal highlight follows the light and the head turn. The painted eye supplies
the iris, eyelid rim and sclera. In a closing hand the four fingertips follow
separate arcs to the palm and the thumb reaches across the index and middle fingers.
Extra story wagons include the story and resident IDs in the host's starting
coordinates for appearance selection. The door seed still controls the room.

### Terrain materials

The original rock study in [`bedrock.png`](../../ui/images/bedrock.png) was generated
with ChatGPT ImageGen. [`bedrockTile`](../../src/assets/bedrock.cpp) downsamples the
opaque image, blends overlapping strips and prepares a 512 × 512 repeating tile.
Each texel stores tangent slopes in RG, roughness in B and luminance in A.
A minimum alpha of one keeps the darkest crevices in the mip chain.
The soil under the rock supplies its tint.
The macOS package checks for the source image. If the file is missing or unusable
at runtime, the terrain retains its usual materials.

### Street materials

The C2PA metadata in `ui/images/quarry.png` identifies ChatGPT (`gpt-image`) as the image generator. The four tiles, in reading order, contain slate, pale limestone, aged oak and grit. On a mixed roof, the renderer can assign slate to slopes, limestone to flared supports and oak to upright faces.

With `ModernGraphics=1`, `ui/street.json` assigns finishes by texture name, ignoring case. The four quadrants of `ui/images/architecture.png` supply limestone, oak, roof tiles and plaster. The corresponding quadrants of `ui/images/street.png` supply door leaves, leaded windows, paving and lime render. At map load, the renderer fits each finish to the original UV layout and generates a material map and mip levels. Animated textures, transparent faces and replacement artwork keep their own appearance.

Frames, sills and supports follow complete window bays. Paving is restricted to level cells near multiple entrances. The same ground texture in open country keeps its earlier treatment. Large roof additions and wagons supply extra collision faces. Other eligible walls and roofs use a detail overlay or their base texture when the atlases are unavailable.

For [house visits](visits.md), the engine fits doors and frames to selected entrances and builds walkable rooms from their floor plans. The walls, windows, floor and furniture use local material keys such as `#room-window` and `#furnishings`. They share the street palette and have fallback colours if the atlases are missing. In Modern, [`roomMaps`](../../src/assets/entryway.cpp) gives the plaster, timber, floors, ceilings, stone, vaults and flagstones a colour map and a material map from the same atlases. The game archives remain unchanged.

### Local 3D preview

With `Models3D=1` in `[mm6r]`, nearby scenery and items can also use meshes reconstructed in memory from the player's frame views. A mesh follows the animation frame, position, size and facing of the object. It is shared across placements and used for reflections and shadows. The original targeting and collision rules stay in force. A single view gives only an estimate of depth.

This applies indoors and outdoors, up to 6400 map units. Trees, flowers and cacti identified by their English decoration descriptions grow from procedural geometry. When the fire system separates a flame from its fixture, the fixture can use a mesh while the flame keeps its effect. Outside, a small patch of grass and stones follows the triangles under the camera. Its distribution depends on tile colours and slope. It skips water and shore tiles. Small ground details receive shadows but do not cast them.

Trees use several stable branching patterns per frame. Distant crowns keep the same forks and fewer leaf sprays. The main view, reflections and shadows use the same orientation and detail level. Grass blades bend above fixed roots. Actor meshes use a finer sampling grid and smooth the surface while keeping the painted views separate at projection seams.

The renderer caches ground cover a cell at a time within three terrain cells of the eye. Crossing a cell boundary keeps the meshes in the overlapping area. Distance and the local height variation of the grass soften the edge. Cells outside the current view skip drawing.

Decorations labelled `barrel` or `keg` use a curved stave mesh with a recessed lid, raised hoops and rivets. The source image sets the size and wood tint.

Authored replacements take priority. Effects, distant objects and frames without a usable surface keep their sprites. Set `Models3D=0` and restart to disable reconstruction and ground detail. No images or meshes from the installation are exported.

## Keys

| Type | Key | Example |
| --- | --- | --- |
| World texture | `tex/<name from bitmaps.lod>` | `tex/wtrtyl` |
| Icon/interface | `ui/<name from icons.lod>` | `ui/footer` |
| Portrait | `portrait/<name>` | `portrait/pc01-01` |
| Item | `item/<icon name>` | `item/sword01` |
| Monster | `monster/<id from dmonlist.bin>` | `monster/goblin_a` |
| Decoration | `decor/<id from ddeclist.bin>` | `decor/tree07` |
| Object/projectile | `object/<id from dobjlist.bin>` | `object/fireball` |
| Sprite (fallback) | `sprite/<name from sprites.lod>` | — |

Keys (other than the examples) do not go into the repository; they are generated locally by `mm6tool inventory`.

## Art pack structure

```
artpack/
  manifest.json
  textures/tex/wtrtyl/albedo.ktx2  normal.ktx2  orm.ktx2
  ui/footer.png  (9-slice in manifest)
  models/monster/goblin_a/model.glb
  fonts/main.ttf
```

`manifest.json`:

```json
{
  "name": "mm6r-hd", "version": "0.3.0", "license": "CC-BY-SA-4.0",
  "entries": {
    "tex/wtrtyl": { "albedo": "textures/tex/wtrtyl/albedo.ktx2",
                    "normal": "textures/tex/wtrtyl/normal.ktx2",
                    "orm": "textures/tex/wtrtyl/orm.ktx2", "scale": 1.0 },
    "ui/footer":  { "image": "ui/footer.png", "slice": [24, 24, 24, 24] },
    "monster/goblin_a": { "model": "models/monster/goblin_a/model.glb",
                          "clips": { "idle": "Idle", "walk": "Walk", "attack": "Attack",
                                     "hit": "Hit", "die": "Die", "dead": "Dead" },
                          "scale": 1.0, "collisionRadius": 60 }
  }
}
```

At startup `assets::Resolver` reads `art/manifest.json` first (the original single pack, ADR-0017), then `art/packs/<folder>/manifest.json` in ascending folder name order. On macOS the root is `~/Library/Application Support/mm6r/art/`. Use names such as `10-base` and `20-detail` to set the order. The last working entry wins **per key**. A missing manifest is fine. A bad manifest is skipped, a missing or unreadable asset falls back to the previous pack and finally to the original. Keys ignore case. File paths are relative to their pack and cannot go through parent directories or symbolic links.

World textures already accept PNG albedo, for example `"tex/brick": {"albedo": "textures/brick.png"}`. The PNG must be the original size or the same integer multiple in both dimensions. Map coordinates and repeats use the original size. Keyed pixels stay transparent, so a fully opaque replacement cannot fill in the water along a shore. Mip levels are made from the replacement. KTX2 and the other material channels above are planned.

For decoration models (`assets::parseGlb`, `assets::placeModel`), use `"decor/<ddeclist.bin name>": {"model": ..., "yaw": degrees, "height": map units}`. Such a model stands for the decoration's sprite on an outdoor map: its triangles join the world's mesh as batches of their own pictures, so they are lit, shaded, cast shadows and mirror in the water as the world does; it is scaled alike every way to the height given, else to the height of the sprite's front view, the middle of its box's bottom where the decoration stands, turned as the decoration faces and by the yaw given. The sprite is not drawn nor casts a shadow, but is still what is pointed at. A pack with no manifest is none; a model that does not load leaves the sprite.

The pack's pictures of sprites, `"sprite/<sprites.lod name>": {"picture": ...}`, stand for one picture of a sprite each (one view of one frame): a PNG framed as the original's whole picture, any number of times larger, drawn in the original's place and at its size, with mip levels of its own; the mirrored views mirror it as they do the original. The first tried: the five views of the ship, redrawn sharp by an image generator from the original's views four times enlarged, their white background made transparent and each stretched over what shows of the original's view (scripts beside the generator, outside the repository).

## Images the game makes (a working set)

What the overlay draws itself (the portraits' rings and tubes, the round buttons, the map's mask, the clock's face, moon and the surface maps of its hands) is made once and kept as PNG files in `mm6r-ui/v<n>/` among mm6r's own written files (`mm6r\` beside the program, ADR-0017; beside the program for a build) (`assets::MadeImages`, `AssetCatalog::made()`): later runs only read them, nothing of it is drawn while playing. A file is named by what it depends on, its size included (`_ring_195x255_9.png`), so another screen size makes its own. `n` (`kMadeVersion`) is raised whenever the drawing of one or what it is made from changes, so that old files are not shown. Some are made from the original's pictures (the round buttons), so they stay out of the repository, as the player's data.

## Formats

- Textures: KTX2 + Basis Universal (BC7 on desktop); sources — 16-bit PNG in a separate artists' repository.
- Models: binary glTF 2.0 (`.glb`), meters, Z up (Blender export with rotation), up to 4 bones per vertex, up to 64 bones per model, PBR metal/rough.
- Interface: PNG RGBA, authored for a height of 1080, 9-slice for frames.
- Fonts: TTF → MSDF atlas at build time.

## Tools (`mm6tool`)

| Command | What it does |
| --- | --- |
| `mm6tool inventory <data>` | List of all keys with sizes, frame counts, categories → `inventory.json` + CSV |
| `mm6tool extract <data> <out>` | Export originals to PNG/JSON as reference for artists (locally!) |
| `mm6tool unpack <archive> <out>` | The files of a `.lod`, a save (`.mm6`), a `.snd` or a `.vid` ready to open: decompressed, pictures and sprites as PNG, palettes as ACT, sounds as WAV, videos as SMK (locally!) |
| `mm6tool coverage <data> <artpack>` | Replacement percentage by category, list of missing keys |
| `mm6tool upscale <data> <out> --model <onnx>` | Batch AI upscale of textures as a draft (Real-ESRGAN via ONNX Runtime, optional) |
| `mm6tool validate-pack <artpack>` | Checks manifest, formats, sizes, presence of clips |

**Total Commander plugin** (`tools/totalcmd`, Windows): the same archives open as directories, read only. The build makes `mm6r.wcx64` and `mm6r-totalcmd.zip` in `build/<preset>/tools/totalcmd`; opened in Total Commander, the zip installs itself for `.mm6`. The other extensions (`lod`, `snd`, `vid`) are added in Configuration → Options → Plugins → Packer plugins; without that Ctrl+PgDn opens them. Pictures are BMP of 256 colours there, with the original's own palette: their size is known without unpacking them.

## Art production order

1. World textures (upscale draft → manual polishing → PBR maps). Gives the fastest visible result.
2. Interface and fonts.
3. Item and spell icons, portraits.
4. Decorations and trees (3D, instancing).
5. Monsters and NPCs (3D + animations) — the most expensive, prioritized by frequency of appearance.

## 3D models from sprites

ADR-0011 describes a separate workflow for artists preparing glTF replacements from sprite references. Its goal is to match the silhouette, colours, equipment, poses and timing.

1. `mm6tool` exports reference sheets per monster: the five views of a representative frame and the frames of every state with palettes applied (locally).
2. A generative image-to-3D model (Hunyuan3D / TRELLIS class, on a local GPU) builds the mesh and textures; the result is cleaned up and rigged.
3. Animation clips are posed after the sprite frames, with the frame timing of `dsft.bin`.
4. `mm6viewer` compares the model with the sprite at the same camera, direction and frame — the acceptance check.

The generators run outside the build; only their glTF output enters the art pack. The first tried (the ship of Castle Ironfist): Hunyuan3D-2.1 on the local GPU, from the sprite's side view enlarged four times; the turn that makes the model face as the sprite found by matching its outlines against the front, side and back views (the scripts beside the generator, outside the repository).

## References for artists

Exported locally with `mm6tool extract`; artists receive them privately from the project owner, references are not put into the art repository.
