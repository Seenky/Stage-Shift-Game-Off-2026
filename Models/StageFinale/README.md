# Curtain-call props

Handmade theatre miniatures: a six-panel plush tomato and a three-flower felt bouquet with folded kraft and cord. These are cosmetic meshes, not gameplay pickup actors.

| Unreal mesh | Source FBX | Size (X × Y × Z) | Faces (triangles) |
| --- | --- | --- | --- |
| `/Game/DEV/Stage/Finale/SM_Finale_Tomato` | `Export/SM_Finale_Tomato.fbx` | 19.48 × 17.33 × 16.75 cm | 4,406 |
| `/Game/DEV/Stage/Finale/SM_Finale_Bouquet` | `Export/SM_Finale_Bouquet.fbx` | 20.24 × 16.70 × 38.74 cm | 9,472 |

Both use a centered origin and +Z at the stem / bouquet heads. The only UV set in the source FBX is the packed material UV; Unreal creates a lightmap UV on import. Collision is intentionally not generated. Materials use instances of `M_Surface` and the project's existing felt, paper and cord normal/ORM maps.

`StageFinaleProps.blend` is the editable source. Its two named collections keep each sewn panel, paper fold, tie, petal and leaf individually editable. The bouquet sits +30 cm on X only in the studio preview, after the FBX export. Recenter the bouquet before a manual export, or regenerate both FBXs from the deterministic construction script `make_finale_props.py`. The studio light/camera collection is never exported. Run `import_finale_props.py` through Unreal Editor Python to import or refresh the two meshes and their materials; it saves only Finale packages.
