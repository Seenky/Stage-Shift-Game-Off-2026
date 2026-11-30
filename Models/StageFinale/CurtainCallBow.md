# Stage Shift: Curtain-call bow source

- Blender master: `Models/Characters/Base/Base.blend`, rig `RIG_Character001`, Action `CurtainCall_Bow`. The shared source is not stored in Git. The action has a fake user and does not replace the master file's active action.
- Set the Action Editor to `CurtainCall_Bow` and play frames 0–60 at 24 fps. Exit the original NLA strip's tweak mode before choosing the action; temporarily mute the original active seated-idle track if needed.
- The action is keyed on the existing body FK controllers. Corrective drivers on hips, knees and shoulders remain live; no replacement rig or linked mesh is required.
- Frame 23 is the bottom of the bow. The ending is upright. Root drift is zero; motion of evaluated heel and toe surfaces remains below 0.001 native rig unit (0.0005 cm at project export scale).
- Use the existing Stage Shift exporter to export this action as `FBX/Animations/AN_Character001_CurtainCall_Bow.fbx`.
- Runtime: `/Game/DEV/Stage/Finale/AS_Finale_EnsembleBow` on `SK_Character`. The original motion comes from seconds 5.0–7.5 in the Raskolnikov curtain-call trailer clip; outfit, skeleton, camera and trailer assets are not edited by this source transfer.

To recover the editable action onto a clean copy of the Blender master, run `AuthorBaseBow.py` in Blender background mode with the animation-only FBX exported by Unreal from `AS_Finale_EnsembleBow` after the `--` separator. It checks the offline bone/boot data before saving and writes ready, bottom and recovery frames. Do not run it on a file with unsaved work.
