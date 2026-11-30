"""UE editor Python: regenerate the gameplay bow from the authored trailer motion."""
from pathlib import Path
import json
import unreal as u

START_FRAME, END_FRAME, FPS = 150, 225, 30
SOURCE = "/Game/Cinematics/Trailer/V3_Rev/Animation/AS_Trailer_V3_Raskolnikov_CurtainCall"
BODY = "/Game/MODELS/Character/Body/SK_Character_Body"
DESTINATION = "/Game/DEV/Stage/Finale"
NAME = "AS_Finale_EnsembleBow"

def prop(obj, name):
    return obj.get_editor_property(name)

def pose_at(asset, time):
    return u.AnimPoseExtensions.get_anim_pose_at_time(asset, time, u.AnimPoseEvaluationOptions())

def make_bow():
    src = u.load_asset(SOURCE)
    mesh = u.load_asset(BODY)
    skeleton = prop(mesh, "skeleton")
    assert prop(src, "skeleton") == skeleton, (prop(src, "skeleton"), skeleton)
    frames = [pose_at(src, frame/FPS) for frame in range(START_FRAME, END_FRAME+1)]
    bones = [str(b) for b in frames[0].get_bone_names()]
    assert {"root", "head", "foot_l", "foot_r", "ball_l", "ball_r"}.issubset(bones)
    assets = u.EditorAssetLibrary
    assets.make_directory(DESTINATION)
    clip = assets.load_asset(DESTINATION+"/"+NAME) if assets.does_asset_exist(DESTINATION+"/"+NAME) else None
    is_new = clip is None
    if is_new:
        factory = u.AnimSequenceFactory()
        factory.set_editor_property("target_skeleton", skeleton)
        factory.set_editor_property("preview_skeletal_mesh", mesh)
        clip = u.AssetToolsHelpers.get_asset_tools().create_asset(NAME, DESTINATION, u.AnimSequence, factory)
    assert clip and prop(clip,"skeleton") == skeleton
    ctrl = prop(clip,"controller")
    ctrl.open_bracket("Build grounded ensemble bow from trailer source")
    try:
        ctrl.set_frame_rate(u.FrameRate(FPS, 1))
        ctrl.set_number_of_frames(u.FrameNumber(END_FRAME-START_FRAME))
        local = u.AnimPoseSpaces.LOCAL
        for bone in bones:
            if is_new:
                ctrl.add_bone_curve(bone)
            track = [p.get_bone_pose(bone,local) for p in frames]
            assert ctrl.set_bone_track_keys(bone, [t.translation for t in track],
                                           [t.rotation for t in track], [t.scale3d for t in track]), bone
    finally:
        ctrl.close_bracket()
    assert assets.save_loaded_asset(clip,False)
    sample = [pose_at(clip, f/FPS) for f in range(END_FRAME-START_FRAME+1)]
    world = u.AnimPoseSpaces.WORLD
    def xyz(frame,b):
        return frame.get_bone_pose(b,world).translation.to_tuple()
    root_max = max(sum(c*c for c in xyz(p,'root'))**.5 for p in sample)
    drift = {b:max(sum((a-c)**2 for a,c in zip(xyz(p,b),xyz(sample[0],b)))**.5 for p in sample)
             for b in ('foot_l','foot_r','ball_l','ball_r')}
    first,last=xyz(sample[0],'head'),xyz(sample[-1],'head')
    low = min(range(len(sample)),key=lambda i:xyz(sample[i],'head')[2])
    low_head = xyz(sample[low],'head')
    assert root_max < .02 and max(drift.values()) < .1, (root_max,drift)
    assert first[2]-low_head[2] > 8. and last[2]-low_head[2] > 8.,(first,low_head,last)
    report=dict(asset=clip.get_path_name(), skeleton=skeleton.get_path_name(), source=SOURCE,
                source_seconds=[START_FRAME/FPS,END_FRAME/FPS], duration=clip.get_play_length(),
                root_translation_cm=root_max, foot_and_toe_drift_cm=drift,
                head_first_cm=first, head_low_cm=low_head, head_last_cm=last, deepest_bow_at_seconds=low/FPS)
    out = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()), "Saved/StageShiftReview/FinaleBow")
    out.mkdir(parents=True,exist_ok=True)
    (out/"bow-report.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
    print("ENSEMBLE_BOW_VERIFIED",report)

if __name__ == "__main__":
    make_bow()
