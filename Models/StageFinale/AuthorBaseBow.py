"""Transfer the reviewed Stage Shift bow to editable controls in Base.blend.

Blender background: blender -b Models/Characters/Base/Base.blend --python
Models/StageFinale/AuthorBaseBow.py -- UE_EnsembleBow.fbx [optional_review_directory]

Requires the animation-only FBX exported from the shared Unreal skeleton.
The file is saved only after numerical pose/contact validation and restore.
"""
import json
import sys
from pathlib import Path
from statistics import median
import bpy
import numpy as np
from mathutils import Matrix

ACTION_NAME = "CurtainCall_Bow"
RIG_NAME = "RIG_Character001"
DURATION_SECONDS = 2.5

def transform_fit(source, base, names):
    """Align FBX bind poses; orientations can differ per bone across exchange."""
    a = np.array([source.matrix_world @ source.data.bones[n].head_local for n in names])
    b = np.array([base.data.bones[n].head_local for n in names])
    ac,bc = a-a.mean(0), b-b.mean(0)
    u,s,vt = np.linalg.svd(ac.T @ bc)
    scale = sum(s) / (ac**2).sum()
    linear = scale * (u @ vt).T
    offset = b.mean(0) - linear @ a.mean(0)
    delta = (a @ linear.T) + offset - b
    m = Matrix.Identity(4)
    for i in range(3):
        for j in range(3): m[i][j] = float(linear[i][j])
        m[i][3] = float(offset[i])
    return m, float(scale), float(np.max(np.linalg.norm(delta,axis=1)))

def set_control(control, desired, parent_pose, frame, previous_rotation):
    bone = control.bone
    if control.parent:
        local = bone.convert_local_to_pose(desired, bone.matrix_local,
            parent_matrix=parent_pose,parent_matrix_local=control.parent.bone.matrix_local,invert=True)
    else:
        local = bone.convert_local_to_pose(desired,bone.matrix_local,invert=True)
    loc, rot, scale = local.decompose()
    if control.name in previous_rotation:
        rot.make_compatible(previous_rotation[control.name])
    previous_rotation[control.name] = rot.copy()
    assert control.rotation_mode == "QUATERNION", control.name
    control.location, control.rotation_quaternion, control.scale = loc, rot, scale
    for path in ("location","rotation_quaternion","scale"):
        control.keyframe_insert(data_path=path,frame=frame,group=control.name)

def render_review(scene, rig, out, frames, facing, head_height):
    from mathutils import Vector
    keep = {"Body", "Shirt", "Vest", "Legs", "Boots", "Hat", "Hair",
        "Face_Eye.L", "Face_Eye.R", "Face_Brow.L", "Face_Brow.R", "Face_Mouth"}
    outfit=bpy.data.collections.get("Outfit001")
    if outfit: keep.update(o.name for o in outfit.all_objects if o.type=="MESH")
    keep.difference_update({"Boots","Legs","Shirt","Vest"})
    old_hide = {o:o.hide_render for o in scene.objects}
    old_camera=scene.camera
    camera = bpy.data.cameras.new("Bow Review Camera")
    camera_obj = bpy.data.objects.new("Bow Review Camera", camera)
    scene.collection.objects.link(camera_obj)
    center=rig.matrix_world @ Vector((0,0,head_height*.66))
    side=Vector((-facing.y,facing.x,0))
    camera_obj.location = center + head_height*(facing*2.6 + side*1.18 + Vector((0,0,.68)))
    camera_obj.rotation_euler=(center-camera_obj.location).to_track_quat('-Z','Y').to_euler()
    camera.type='ORTHO'
    camera.ortho_scale=head_height*1.72
    camera.clip_end=head_height*10
    scene.camera=camera_obj
    for obj in old_hide: obj.hide_render = obj.name not in keep
    scene.render.engine='BLENDER_WORKBENCH'
    scene.display.shading.light='STUDIO'
    scene.display.shading.studiolight_rotate_z=.3
    scene.display.shading.color_type='MATERIAL'
    scene.display.shading.show_shadows=True
    scene.display.shading.show_cavity=True
    scene.display.shading.cavity_type='BOTH'
    scene.display.shading.show_object_outline=True
    scene.display.shading.background_type='WORLD'
    scene.render.resolution_x=768
    scene.render.resolution_y=768
    scene.render.resolution_percentage=100
    scene.render.image_settings.file_format='PNG'
    try:
        for name,frame in frames.items():
            scene.frame_set(frame)
            scene.render.filepath=str(out/(name+'.png'))
            bpy.ops.render.render(write_still=True)
    finally:
        for obj,state in old_hide.items(): obj.hide_render=state
        scene.camera=old_camera
        bpy.data.objects.remove(camera_obj,do_unlink=True)
        bpy.data.cameras.remove(camera)

def main():
    fbx = Path(sys.argv[sys.argv.index("--")+1]).resolve()
    out = Path(sys.argv[sys.argv.index("--")+2]).resolve() if len(sys.argv) > sys.argv.index("--")+2 else fbx.parent
    out.mkdir(exist_ok=True,parents=True)
    assert fbx.is_file(), fbx
    scene=bpy.context.scene
    rig=bpy.data.objects[RIG_NAME]
    ad=rig.animation_data
    old_action,old_slot,old_nla=ad.action,ad.action_slot,ad.use_nla
    old_frame,old_subframe=scene.frame_current,scene.frame_subframe
    old_fps,old_fps_base=scene.render.fps,scene.render.fps_base
    old_tweak=ad.use_tweak_mode
    old_pose=rig.data.pose_position
    old_active=bpy.context.view_layer.objects.active
    old_selection=[o for o in bpy.context.selected_objects]
    old_pose_basis={b.name:b.matrix_basis.copy() for b in rig.pose.bones}
    old_properties={k:rig[k] for k in ('IK_arm_l','IK_arm_r','IK_leg_l','IK_leg_r')}
    old_object=set(bpy.data.objects)
    old_actions=set(bpy.data.actions)
    old_armatures=set(bpy.data.armatures)
    old_images=set(bpy.data.images)
    old_materials=set(bpy.data.materials)
    old_meshes=set(bpy.data.meshes)
    if old_tweak: ad.use_tweak_mode=False
    ad.use_nla=False
    rig.data.pose_position='POSE'
    desired_act=bpy.data.actions.get(ACTION_NAME)
    assert not desired_act, "Remove or rename the existing Bow Action before replacing it"
    bpy.ops.import_scene.fbx(filepath=str(fbx), use_anim=True, anim_offset=0.0)
    source,=[o for o in bpy.data.objects if o not in old_object and o.type=='ARMATURE']
    incoming=source.animation_data.action
    assert incoming
    source_fps=scene.render.fps/scene.render.fps_base
    scene.render.fps,scene.render.fps_base=old_fps,old_fps_base
    bpy.context.view_layer.update()
    mapping={}
    for d in rig.pose.bones:
        if not d.bone.use_deform or d.name not in source.pose.bones: continue
        follow=next((c for c in d.constraints if c.type=='COPY_TRANSFORMS' and c.name.startswith('Follow CTRL') and c.target == rig),None)
        if follow and rig.pose.bones[follow.subtarget].rotation_mode == 'QUATERNION':
            assert follow.owner_space == follow.target_space and follow.mix_mode=='REPLACE', (d.name,follow.owner_space,follow.target_space,follow.mix_mode)
            mapping[d.name]=follow.subtarget
    essential={'root','pelvis','head','spine_03','foot_l','foot_r','ball_l','ball_r','hand_l','hand_r'}
    print('BOW_FBX_IMPORTED',source.name,bpy.context.scene.render.fps,source.matrix_world,[(b.name,b.parent.name if b.parent else '') for b in source.pose.bones])
    assert essential-{'root'} <= mapping.keys(), essential - mapping.keys()
    landmark=[n for n in mapping if not n.startswith('COR_')]
    fit, scale, error=transform_fit(source,rig,landmark)
    assert error < .025, ("bind fit",scale,error)
    # Keep the stage orientation/translation of the destination rig, not the export armature transform.
    src_to_dst = fit @ source.matrix_world
    src_rest_inverse = {n:source.data.bones[n].matrix_local.inverted() for n in mapping}
    dst_rest = {n:rig.data.bones[n].matrix_local.copy() for n in mapping}
    t0,t1=map(float,incoming.frame_range)
    frame_count=round(DURATION_SECONDS*scene.render.fps/scene.render.fps_base)
    assert abs((t1-t0)-DURATION_SECONDS*source_fps)<2.1,(t0,t1,source_fps,frame_count)
    wanted=[]
    for f in range(frame_count+1):
        sf=t0+(t1-t0)*f/frame_count
        scene.frame_set(int(sf),subframe=sf-int(sf))
        deps=bpy.context.evaluated_depsgraph_get()
        p=source.evaluated_get(deps).pose.bones
        wanted.append({n:src_to_dst @ p[n].matrix @ src_rest_inverse[n] @ src_to_dst.inverted() @ dst_rest[n] for n in mapping})
    if 'root' not in mapping:
        mapping['root']='CTRL_root'
        for poses in wanted: poses['root']=rig.data.bones['root'].matrix_local.copy()
    action=bpy.data.actions.new(ACTION_NAME)
    action.use_fake_user=True
    action["Stage Shift Source"] = "AS_Finale_EnsembleBow, 2.5s. Baked to editable body FK controls."
    ad.action=action
    rot_previous={}
    for k in old_properties:
        rig[k]=0.
        rig.keyframe_insert(data_path='["'+k+'"]',frame=0,group="IK/FK")
        rig.keyframe_insert(data_path='["'+k+'"]',frame=frame_count,group="IK/FK")
    ctrls={v:rig.pose.bones[v] for v in mapping.values()}
    name_to_deform={v:k for k,v in mapping.items()}
    assert all(not b.parent or b.parent.name in ctrls for b in ctrls.values()), [(b.name,b.parent.name) for b in ctrls.values() if b.parent and b.parent.name not in ctrls]
    for f,poses in enumerate(wanted):
        for name,ctrl in ctrls.items():
            parent_pose=poses[name_to_deform[ctrl.parent.name]] if ctrl.parent else None
            set_control(ctrl,poses[name_to_deform[name]],parent_pose,f,rot_previous)
    for layer in action.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for curve in bag.fcurves:
                    for key in curve.keyframe_points: key.interpolation='LINEAR'
    # Check evaluated boot surfaces in addition to the foot/toe bones.
    outfit=bpy.data.collections["Outfit001"]
    boot=next((o for o in outfit.all_objects if o.name.startswith("Boots") and o.find_armature()==rig),None)
    print("BOW_SOURCE_BOOTS",[(o.name,[c.name for c in o.users_collection],o.hide_get(),o.hide_viewport,tuple(o.location)) for o in scene.objects if o.name.startswith("Boots")])
    assert boot and boot.find_armature() == rig
    group_map={g.index:g.name for g in boot.vertex_groups}
    foot_side=[[],[]]
    joint_names=('foot_l','foot_r','ball_l','ball_r')
    for v in boot.data.vertices:
        scores=[sum(g.weight for g in v.groups if group_map[g.group].endswith('_'+side)) for side in ('l','r')]
        foot_side[scores[1]>scores[0]].append(v.index)
    assert all(len(s)>8 for s in foot_side)
    head=[]
    boot_sol=[]
    sole_patch_ids=[]
    heel_toe_heights=[]
    foot_samples={n:[] for n in joint_names}
    root_samples=[]
    max_fit=0.
    for f in range(frame_count+1):
        scene.frame_set(f)
        dg=bpy.context.evaluated_depsgraph_get()
        ev=rig.evaluated_get(dg)
        for n in mapping:
            max_fit=max(max_fit,(ev.pose.bones[n].matrix.translation-wanted[f][n].translation).length)
        for n in joint_names: foot_samples[n].append(ev.pose.bones[n].matrix.translation.copy())
        root_samples.append(ev.pose.bones['root'].matrix.translation.copy())
        head.append(list(ev.pose.bones['head'].matrix.translation))
        evboot=boot.evaluated_get(dg)
        mesh=evboot.to_mesh()
        mx=rig.matrix_world.inverted() @ evboot.matrix_world
        if f == 0:
            for label, indices in zip(('l','r'),foot_side):
                origin=foot_samples['foot_'+label][0]
                forward=foot_samples['ball_'+label][0]-origin
                forward.z=0
                forward.normalize()
                order=sorted(indices,key=lambda i:((mx @ mesh.vertices[i].co)-origin).dot(forward))
                count=max(10,len(order)//5)
                sole_patch_ids.extend([order[:count],order[-count:]])
        def height(indices):
            return median(sorted(float((mx @ mesh.vertices[i].co).z) for i in indices)[:10])
        boot_sol.append([height(indices) for indices in foot_side])
        heel_toe_heights.append([height(indices) for indices in sole_patch_ids])
        evboot.to_mesh_clear()
    drift=lambda track:max((x-track[0]).length for x in track)
    drift_by_bone={n:drift(foot_samples[n]) for n in joint_names}
    sole_drift=[max(abs(s[i]-boot_sol[0][i]) for s in boot_sol) for i in range(2)]
    patch_drift=[max(abs(s[i]-heel_toe_heights[0][i]) for s in heel_toe_heights) for i in range(4)]
    deepest=min(range(len(head)),key=lambda f:head[f][2])
    report=dict(action=action.name,source_fbx=str(fbx),rig=rig.name,source_frame_range=[t0,t1],
                destination_frame_range=[0,frame_count],fps=scene.render.fps,scale=scale,
                bind_fit_native_units=error,pose_fit_native_units=max_fit,root_drift_native_units=drift(root_samples),
                joint_drift_native_units=drift_by_bone,sole_drift_native_units=sole_drift,sole_z_native_units=boot_sol[0],
                heel_toe_start_z_native_units=heel_toe_heights[0], heel_toe_drift_native_units=patch_drift,
                head_height_drop_native_units=head[0][2]-head[deepest][2], deepest_frame=deepest)
    (out/"base-bow-report.json").write_text(json.dumps(report,indent=2))
    assert max_fit<.01 and max(drift_by_bone.values())<.004 and max(sole_drift+patch_drift)<.005,report
    assert report['root_drift_native_units']<.002 and report['head_height_drop_native_units']>15.,report
    for obj in set(bpy.data.objects)-old_object: bpy.data.objects.remove(obj,do_unlink=True)
    for db, old in ((bpy.data.actions,old_actions|{action}),(bpy.data.armatures,old_armatures),
         (bpy.data.meshes,old_meshes),(bpy.data.materials,old_materials),(bpy.data.images,old_images)):
        for data in set(db)-old:
            if not data.users: db.remove(data)
    # Restore original editor state before saving the targeted addition.
    ad.action=old_action
    if old_slot: ad.action_slot=old_slot
    ad.use_nla=old_nla
    if old_tweak: ad.use_tweak_mode=True
    rig.data.pose_position=old_pose
    for k,value in old_properties.items(): rig[k]=value
    for b in rig.pose.bones: b.matrix_basis=old_pose_basis[b.name]
    for obj in bpy.context.selected_objects: obj.select_set(False)
    for obj in old_selection: obj.select_set(True)
    bpy.context.view_layer.objects.active=old_active
    scene.frame_set(old_frame,subframe=old_subframe)
    bpy.context.preferences.filepaths.save_version=0
    assert bpy.ops.wm.save_as_mainfile(filepath=bpy.data.filepath,compress=True)=={'FINISHED'}
    print("BASE_CURTAIN_CALL_BOW_SAVED",report)
    # Review changes after save so scene preferences/camera/visibility are not altered on disk.
    rig.data.pose_position='POSE'; ad.use_tweak_mode=False; ad.use_nla=False; ad.action=action
    from mathutils import Vector
    h=rig.matrix_world.to_3x3() @ (Vector(head[deepest])-Vector(head[0])); h.z=0; h.normalize()
    render_review(scene,rig,out,{"Bow_00_Ready":0,"Bow_01_Bottom":deepest,"Bow_02_Recover":frame_count},h,head[0][2])

if __name__=="__main__":
    main()
