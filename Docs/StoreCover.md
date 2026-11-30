# Stage Shift: itch.io cover

Open **`Content/Cinematics/StoreCover/L_StageShift_StoreCover`**. This is a standalone artwork set, not a gameplay map. It reuses the in-game cast, backdrop and wordmark, with dedicated theatre modules for the artwork.

1. Open `LS_StageShift_StoreCover` in Sequencer and lock the viewport to the camera cut.
2. In Movie Render Queue, add that sequence with `L_StageShift_StoreCover` as its map and apply `MRQ_StoreCover_1260x1000`.
3. The preset outputs one PNG frame to `Saved/StageShiftReview/StoreCover/Render`. The camera and both export sizes use the same **63:50** ratio. Export at 630×500 for the smaller listing asset without a crop.

The cast, scenery, lights, camera and logo are separate Outliner items under **Store Cover**. To render without the title, hide the actor **Logo | existing Stage Shift wordmark** in game. The two `AS_StoreCover_*` poses belong exclusively to this level. Do not change the shared character presets or trailer logo material when adjusting this artwork.

## Cover-only scenery

- Source: `Models/StoreCover/StageShift_StoreCover_Theatre.blend`. It has named collections for the cottage flat, raised timber platform, painted arch, Fresnel and the two side wings. The FBX files in `Models/StoreCover/Export` retain their independent pivots and UVs.
- The 92 cm timber platform has separate deck and apron boards. The cottage flat has exposed corrugation, a UV-mapped painted face, a diagonal timber brace, a short return and a two-rivet wooden foot. Edit the modules in Blender; reimport each mesh by name, preserving its material-slot mapping.
- The Fresnel housing, spotlight and theatrical haze are separate editable actors. The spotlight points down from the lens, and the lens itself is emissive. The spotlight creates the beam and lights the actress and deck.
- Keep the material variants in `Content/Cinematics/StoreCover/Materials`. They reuse the project's paper, timber, iron and brass masters; do not apply cover tints to shared materials. The render preset disables texture streaming, uses 16x anisotropic filtering and favors LOD 0.

## Painted scenery and open side wings

- `Models/StoreCover/Textures/Cover_ScenicPaint_BaseColor.png` is the 1536 × 1024 colour artwork linked by the Blender source and assigned to `MI_Cover_ScenicPaint` in Unreal. It is a generated diffuse-only painting: flat full-bleed matte gouache on aged kraft, ochre villa with a rust-red roof and arched windows on the leading edge, faded blue-gray sky, olive cypresses and undergrowth. No studio lighting, typography, characters or objects are baked in. The geometry supplies all corrugation, depth and shading.
- The right wing is a floor-length gathered panel with a separately modeled braided cord in its Blender collection. The left wing is a darker, nearly flat length of velvet behind the wordmark. Both use `M_Cover_WingVelvet` with project cloth maps and independent wine tints. There is deliberately no top valance.