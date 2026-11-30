"""Author the two persistent Crime & Punishment dressing-room doors in the loaded map."""
from pathlib import Path
import json
import unreal as u

MAP = "/Game/LVL/Game/CrimeAndPunishment/LVL_CrimeAndPunishment"
ART = MAP.rsplit("/", 1)[0] + "/Theatre/Meshes"
WORLD = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
ACTORS = u.get_editor_subsystem(u.EditorActorSubsystem)
LEVEL = u.get_editor_subsystem(u.LevelEditorSubsystem)

def v(x, y, z):
    return u.Vector(float(x), float(y), float(z))

def asset(path):
    found = u.load_asset(ART + path)
    assert found is not None, path
    return found

def named_actor(label, cls, location, yaw=0):
    match = next((a for a in ACTORS.get_all_level_actors() if a.get_actor_label() == label), None)
    if match is None:
        match = ACTORS.spawn_actor_from_class(cls, location, u.Rotator(yaw=yaw))
        assert match is not None, label
        match.set_actor_label(label)
    # Spawning into a rotating/streaming level would make these landmarks move.
    assert match.get_outer().get_outer().get_path_name().split(".")[0] == MAP, match.get_path_name()
    match.set_actor_location_and_rotation(location, u.Rotator(yaw=yaw), False, True)
    match.set_folder_path(u.Name("Theatre/Dressing Rooms"))
    return match

def place_mesh(label, mesh, location, yaw=0, scale=None, movable=False):
    actor = named_actor(label, u.StaticMeshActor, location, yaw)
    component = actor.static_mesh_component
    component.set_static_mesh(mesh)
    if movable:
        component.set_mobility(u.ComponentMobility.MOVABLE)
    component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    actor.set_actor_scale3d(scale or v(1, 1, 1))
    return actor

def dimensions(mesh):
    b = mesh.get_bounding_box()
    return (b.min + b.max) * .5, (b.max - b.min) * .5

def author():
    assert WORLD and WORLD.get_path_name().split(".")[0] == MAP, WORLD
    frame_mesh = asset("/Scenery/SM_CP_PaneledDoorFrame")
    leaf_mesh = asset("/Scenery/SM_CP_PaneledDoorLeaf")
    wall_mesh = asset("/Modules/Architecture/SM_CP_Theatre_Wall_4m")
    frame_center, frame_extent = dimensions(frame_mesh)
    leaf_center, leaf_extent = dimensions(leaf_mesh)
    assert frame_extent.x > frame_extent.y, frame_extent
    assert leaf_extent.x > leaf_extent.y, leaf_extent
    # Preserve the handmade fit, pivot each leaf at its original near-edge origin.
    assert abs(leaf_center.x) > leaf_extent.x * .6, leaf_center

    report = {}
    for side, sign in (("Left", -1), ("Right", 1)):
        title = f"{side} Dressing Room"
        x, y = -802, sign * 1225
        facing = -sign * 90
        anchor = named_actor(title + " | Threshold", u.TargetPoint, v(x, y, 1), facing)
        anchor.tags = [u.Name("StageDressingRoom")]
        door_location = v(x - leaf_center.x, y - leaf_center.y, 1)
        door = named_actor(title + " | Hinge", u.StageDoor, door_location)
        door.tags = [u.Name("StageDressingDoor")]
        door.root_component.set_mobility(u.ComponentMobility.MOVABLE)
        door.set_editor_property("rotation_offset", u.Rotator(yaw=-sign * (1 if leaf_center.x > 0 else -1) * 82))
        door.set_editor_property("open_time", .54)

        leaf = place_mesh(title + " | Door Leaf", leaf_mesh, door_location, movable=True)
        leaf.attach_to_actor(door, u.Name("None"), u.AttachmentRule.KEEP_WORLD, u.AttachmentRule.KEEP_WORLD, u.AttachmentRule.KEEP_WORLD, False)
        place_mesh(title + " | Frame", frame_mesh, v(x - frame_center.x, y, 1))
        # Side returns conceal costume swaps behind the portal without changing collision or existing navigation.
        for name, cx in (("Front jamb return", x - frame_extent.x - 61), ("Rear jamb return", x + frame_extent.x + 61)):
            place_mesh(title + " | " + name, wall_mesh, v(cx, y, 1), 90, v(.62, .31, .56))
        # This wall panel is thin in local X. Pitch it onto its back and center its long local Z span.
        roof_center, _ = dimensions(wall_mesh)
        cap = place_mesh(title + " | Top masking soffit", wall_mesh, v(x + roof_center.z * .84, y + sign * 86, 280), 0, v(.55, .43, .84))
        cap.set_actor_rotation(u.Rotator(pitch=90), True)

        closed_center, closed_bounds = leaf.get_actor_bounds(False)
        assert abs(closed_center.x - x) < 1 and abs(closed_center.y - y) < 1, closed_center
        report[side] = dict(threshold=[x, y, 1], doorway_half_width=round(frame_extent.x, 2),
                            hinge=list(door_location.to_tuple()),
                            approach=list((anchor.get_actor_location() + anchor.get_actor_forward_vector() * 140).to_tuple()),
                            interior=list((anchor.get_actor_location() - anchor.get_actor_forward_vector() * 74).to_tuple()),
                            leaf_half_width=round(closed_bounds.x, 2))
    assert LEVEL.save_current_level(), "Could not save dressing-room map"
    evidence = Path(u.Paths.project_saved_dir()) / "StageShiftReview" / "Finale" / "dressing-authored.json"
    evidence.parent.mkdir(parents=True, exist_ok=True)
    evidence.write_text(json.dumps(report, indent=2), encoding="utf8")
    print("DRESSING_PORTALS_AUTHORED", json.dumps(report))

if __name__ == "__main__":
    author()
