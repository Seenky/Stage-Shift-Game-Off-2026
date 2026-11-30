# Curtain-call props

Handmade theatre miniatures: a six-panel plush tomato and a three-flower felt bouquet with folded kraft and cord. These are cosmetic meshes, not gameplay pickup actors.

| Unreal mesh | Source FBX | Size (X × Y × Z) | Faces (triangles) |
| --- | --- | --- | --- |
| `/Game/DEV/Stage/Finale/SM_Finale_Tomato` | `Export/SM_Finale_Tomato.fbx` | 19.27 × 17.72 × 16.86 cm | 1,762 |
| `/Game/DEV/Stage/Finale/SM_Finale_Bouquet` | `Export/SM_Finale_Bouquet.fbx` | 18.86 × 13.64 × 37.26 cm | 2,872 |

Both use a centered origin and +Z at the stem or bouquet heads. Each mesh renders in one material section and uses a 512 × 512 atlas with Base Color, DirectX Normal and ORM. The exported FBX has one packed material UV channel. Unreal adds the lightmap UV channel on import. The curtain-call director handles projectile contacts.

`StageFinaleProps.blend` holds the editable components and a preview collection with the published atlas UVs. The bouquet is offset by 30 cm in the preview. The FBXs in `Export` are already centered. Keep the named material regions as separate FBX objects when updating the Painter projects. Combine them into one mesh during Unreal import.

The editable Painter projects live under `Surfacing/Painter`. They use the Stage Shift felt, kraft and hemp stacks. Export the three maps to `Surfacing/Textures` with the Stage Shift Unreal ORM preset. The corresponding instances in Unreal are `MI_Finale_TomatoAtlas` and `MI_Finale_BouquetAtlas`.
