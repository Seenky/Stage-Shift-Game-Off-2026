# Stage Shift: itch.io cover

Open **`Content/Cinematics/StoreCover/L_StageShift_StoreCover`**. This is a standalone artwork set, not a gameplay map. It reuses the in-game cast, backdrop and wordmark, with dedicated theatre modules for the artwork.

1. Open `LS_StageShift_StoreCover` in Sequencer and lock the viewport to the camera cut.
2. In Movie Render Queue, add that sequence with `L_StageShift_StoreCover` as its map and apply `MRQ_StoreCover_1260x1000`.
3. The preset outputs one PNG frame to `Saved/StageShiftReview/StoreCover/Render`. The camera and both export sizes use the same **63:50** ratio. Export at 630×500 for the smaller listing asset without a crop.

The cast, scenery, lights, camera and logo are separate Outliner items under **Store Cover**. To render without the title, hide the actors in the **Store Cover/Title** folder in game. The two `AS_StoreCover_*` poses belong exclusively to this level. Do not change the shared character presets or shared menu-title materials when adjusting this artwork.

## Cover-only scenery

- Source: `Models/StoreCover/StageShift_StoreCover_Theatre.blend`. It has named collections for the cottage flat, raised timber platform, painted arch, Fresnel and the two side wings. The FBX files in `Models/StoreCover/Export` retain their independent pivots and UVs.
- The 92 cm timber platform has separate deck and apron boards. The cottage flat has exposed corrugation, a UV-mapped painted face, a diagonal timber brace, a short return and a two-rivet wooden foot. Edit the modules in Blender; reimport each mesh by name, preserving its material-slot mapping.
- The Fresnel housing, spotlight and theatrical haze are separate editable actors. The spotlight points down from the lens, and the lens itself is emissive. The spotlight lights the actress and deck. Its virtual origin sits behind the fixture, opening the beam to roughly the diameter of the Fresnel lens at the lens plane.
- Keep the material variants in `Content/Cinematics/StoreCover/Materials`. They reuse the project's paper, timber, iron and brass masters; do not apply cover tints to shared materials. The render preset disables texture streaming, uses 16x anisotropic filtering and favors LOD 0.

## Painted scenery and open side wings

- `Models/StoreCover/Textures/Cover_ScenicPaint_BaseColor.png` is the 1536 × 1024 colour artwork linked by the Blender source and assigned to `MI_Cover_ScenicPaint` in Unreal. It is a generated diffuse-only painting: flat full-bleed matte gouache on aged kraft, ochre villa with a rust-red roof and arched windows on the leading edge, faded blue-gray sky, olive cypresses and undergrowth. No studio lighting, typography, characters or objects are baked in. The geometry supplies all corrugation, depth and shading.
- The right wing is a floor-length gathered panel with one continuous three-ply hemp cord with two loaded wraps, turnarounds, a crossed hitch, and two unequal braided ends. The braid, its UVs, gathered velvet, edge welts and lock stitches are separate pieces in the Blender collection. The left wing is a darker, nearly flat length of velvet behind the wordmark. Both use `M_Cover_WingVelvet` with project cloth maps and independent wine tints. There is deliberately no top valance.
## Physical logo

- The cover reuses the menu's three-dimensional sewn wordmark, mount cords, masks and spool on the left wing. The cover sign is separated from the stagehand silhouette and occupies the physical foreground, with a dedicated warm light and contact shadows; it is not attached to the camera.

## Offline Path Tracing

- Use `MRQ_StoreCover_PathTracing` for the full 1890 × 1500 still. It is separate from the deferred review preset. Run the editor in D3D12/SM6 with ray tracing, Path Tracing and the GPU skin cache enabled for this render session. The game project's default rendering configuration is unchanged.
- The Path Tracing pass accumulates spatial samples with an eight-bounce limit and denoising. The camera looks slightly downward, with focus on the stagehand. The cover-only pose has individually solved left and right ground contacts, and bakes the existing shoulder, elbow and wrist corrective bones. The cover variant `SK_Cover_Outfit_001` removes the lopsided torso pull from the sleeve after the armpit transition. The Blender weights and FBX are in `Models/StoreCover/Characters`. It uses the shared skeleton and the original material slots, without changing the shared outfit, player preset or gameplay animations.
- The standing stagehand keeps both toes on one plane with the lower hand clear of the bent leg. Lizaveta uses a staged moment from the existing forward-fall animation, toward the audience, with asymmetric arms, both boots clear of the platform, with the right leg trailing behind and the boot openings under the hem, and a baked surprise expression, kept inside the cover assets.

- The stagehand has a held one-eye wink and a slight lifted mouth corner on the cover animation only.
- The cottage flat keeps a 13.5-degree lean toward the stage. Its cover-only width and the left wing placement leave a 28 cm gap between their world bounds. The stagehand hand targets follow the flat. Lizaveta turns toward the audience with her whole body, with a local head lift and no counter-twist.

## Poster composition B

This is the alternate store-cover composition: Lizaveta is about 24% bigger in the camera without scaling her mesh or altering the jump pose. The flat keeps its lean, but shows less of the painted face. The cover stage instance is about 75 cm tall to reduce the apron without crowding the feet. Only cover-level blocking and its grip pose change; the original cover is retained in the previous revision.

The finish pass keeps composition B and the original jump pose. A relocated, softer stage bounce removes the hard patch on the hair without changing the hair mesh. The cover floor and sign use matte instance overrides. The Blender source and both FBX exports retain their pivots and slots; corrugation tips, lip wear, and per-board grain offsets are authored on the actual meshes.

### Backstage floor and right wing

The cover uses its own oak floor mesh, with staggered end joints, slightly varied beveled edges, four oak finishes, and a solid backing under the seams. The quieter worn finish runs by the stagehand and scenery brace. The right wing has secondary folds above and below its existing braided tieback; the sewn edge and rope geometry are unchanged. A raking light reveals the relief without opening up the shadowed backdrop. Both updated props have editable Blender collections and matching FBX exports.

The current tieback uses slimmer, muted flax. The taut wraps and crossed hitch are modeled, and the two free tails are settled separately under gravity against the curtain surface and baked into the Blender mesh. The still does not run a rope simulation in Unreal. The finish is assigned only on the cover-specific detailed wing; curtain folds, sewn piping and stitch meshes remain unchanged.

The physical sign keeps the original lettering, sewn trim, masks and mount cords. The cover uses the original lighter wine tint and a substantially larger sign, placed closer to the camera than the foreground performer. Its lower edge overlaps only the cap silhouette; every letter and the face remain visible. The existing menu sign and cover camera are unchanged.

The cover-specific stagehand pose rests the left elbow on the flat with a relaxed wrist, and places the right hand by the waist. Both upper-arm and forearm lengths and local bone scales are preserved. Sleeve corrective bones are evaluated for the new bend. The wide Fresnel beam and global exposure stay fixed; the title sidelight and scenic rim are reduced, with more separation at the actress.

## Backstage detail pass

The reference dressing is isolated to the cover. It includes a cross-braced oak flight crate with a pinned red star flag, a fly pulley and its canvas counterweight, airborne cue sheets, a held paper scroll, a printed Act II clipboard, curtain bullion and tassel, gaffer tape, and riveted repairs. Edit the modeled accents in `Models/StoreCover/ReferenceFinish/Cover_ReferenceFinish.blend`. The matching FBX files are next to the blend. The optional Blender generators run in the order `make_props.py`, `make_dressing.py`, `make_finish_trims.py`; the last reads the existing detailed curtain to fit the hem. To preserve handwritten edits, re-export the selected collection from the blend rather than rerunning the generators.

Amber bounce and reduced cover-only floor roughness create real Path Tracing reflections. The tiny dust meshes are seeded and static for the held storefront image, not a gameplay VFX system. The camera, held poses, wordmark, and shared gameplay materials are unchanged.

## Reference-matched 4:3 camera

The primary still uses a 36 mm virtual lens, a 36 × 27 mm filmback, and the 1920 × 1440 Path Tracing preset. Keep the 4:3 master for reference review. For other store thumbnails, crop a copy explicitly instead of stretching the image.

Both light fixtures are separate editable modules in `Models/StoreCover/ReferenceFinish/Cover_Lamps.blend` and are exported with `make_lamps.py`. The stage Fresnel faces local +X, has a stepped lens, curved steel housing, cast bezel, screws, rounded yoke, clamp and cable. Keep the spotlight axis collinear with the lens pivot; the beam's virtual apex is 57 cm behind the lens pivot. The caged lantern uses a Z-up floor pivot and a separate point light above its wick. Neither source replaces the gameplay or menu lantern.

The foreground touring case, upright spool and re-handed oak crate are in `Cover_SetDressing.blend` (generator `make_set_dressing.py`, based on the original reference dressing). The rolled canvas and cut-paper backdrop are in `Cover_Backdrop.blend` (generator `make_backdrop.py`). Export each collection separately. The stage and scenery remain fully editable in the cover level, with no reference image used as a backdrop.

The clipboard and thread spool meet the usable lid, not the case's decorative corner guards. During blocking the clipboard's transformed Blender vertices are tested against the lid surface. The depth gaps between the foreground case, tall crate, rolled canvas and rear case are deliberate even where their silhouettes overlap. The near boot and scenic brace must remain separated, and the cover-only held pose must not change arm bone lengths or scales. Confirm lamp, cloth and prop placement from the final camera and from an oblique editor view after editing any module.
