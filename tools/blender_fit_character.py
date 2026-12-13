r"""blender_fit_character.py - fit a 3D model to a Gurumin character's skeleton in Blender, ready for character_model.py.

  "<blender.exe>" --background --python tools/blender_fit_character.py -- <template.it3> <model> <out.glb> [options]

  <template.it3>  the character to replace (for Parin: 3ddata\char02b0.it3, or another costume)
  <model>         .obj, .fbx, .glb/.gltf, .dae or .blend (every mesh in it is used)
  <out.glb>       the fitted character, for: python tools/character_model.py import <template.it3> <out.glb> <new.it3>

  --height H      model height in game units (default: twice the template's hip height, a human's proportions)
  --turn DEG      turn the model around the vertical axis first (it must face -Y, Blender's front view)
  --keep NAMES    template meshes to keep, comma-separated (default: keep everything except the body, head and face)
  --no-arm-match  bind in the template's own pose (use when the model already stands like the template)
  --preview PNG   also render front and side views of the result

The script exports the template with character_model.py, imports the model, scales it to the height, stands it on
the ground at the template's centre, deletes the template meshes it replaces and binds the model with automatic
weights to the bones the game skins. When the model's arms are raised more than the template's, the template's arms
are posed like the model's for binding, then the model is bent into the template's pose.
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import character_model  # noqa: E402

REPLACED_BY_DEFAULT = ("char02b.lwo", "char02bh.lwo", "face_")
# Bones the game moves by its own hair and cloth physics; a new model should not follow them.
PHYSICS_BONE_WORDS = ("osage", "hair", "chack")
ARM_CHAIN = ("Clavicle", "UpperArm", "Forearm", "Hand", "Finger0")
ARM_MATCH_MIN_DEGREES = 10.0


def parse_args():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if len(args) < 3:
        sys.exit(__doc__)
    options = {"template": args[0], "model": args[1], "out": args[2], "height": None, "turn": 0.0,
               "keep": None, "arm_match": True, "preview": None}
    rest = args[3:]
    while rest:
        flag = rest.pop(0)
        if flag == "--height":
            options["height"] = float(rest.pop(0))
        elif flag == "--turn":
            options["turn"] = float(rest.pop(0))
        elif flag == "--keep":
            options["keep"] = [name.strip() for name in rest.pop(0).split(",") if name.strip()]
        elif flag == "--no-arm-match":
            options["arm_match"] = False
        elif flag == "--preview":
            options["preview"] = rest.pop(0)
        else:
            sys.exit("unknown option %s\n%s" % (flag, __doc__))
    return options


def import_any(path):
    before = set(bpy.data.objects)
    extension = os.path.splitext(path)[1].lower()
    if extension == ".obj":
        bpy.ops.wm.obj_import(filepath=path)
    elif extension == ".fbx":
        bpy.ops.import_scene.fbx(filepath=path)
    elif extension in (".glb", ".gltf"):
        bpy.ops.import_scene.gltf(filepath=path)
    elif extension == ".dae":
        bpy.ops.wm.collada_import(filepath=path)
    elif extension == ".blend":
        with bpy.data.libraries.load(path) as (source, target):
            target.objects = source.objects
        for obj in target.objects:
            if obj is not None:
                bpy.context.scene.collection.objects.link(obj)
    else:
        sys.exit("unsupported model type: " + extension)
    return [obj for obj in bpy.data.objects if obj not in before]


def select_only(objects, active=None):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = active or (objects[0] if objects else None)


def join_model_meshes(objects):
    """Makes the imported model one mesh object with its transforms applied and no armature of its own."""
    meshes = [obj for obj in objects if obj.type == "MESH"]
    if not meshes:
        sys.exit("the model has no meshes")
    for obj in meshes:
        for modifier in list(obj.modifiers):
            if modifier.type == "ARMATURE":
                obj.modifiers.remove(modifier)
        world = obj.matrix_world.copy()
        obj.parent = None
        obj.matrix_world = world
        obj.vertex_groups.clear()
    for obj in objects:
        if obj.type != "MESH":
            bpy.data.objects.remove(obj, do_unlink=True)
    select_only(meshes)
    if len(meshes) > 1:
        bpy.ops.object.join()
    model = bpy.context.view_layer.objects.active
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    model.name = "imported model"
    return model


def world_bounds(objects):
    points = [obj.matrix_world @ Vector(corner) for obj in objects for corner in obj.bound_box]
    low = Vector((min(p[i] for p in points) for i in range(3)))
    high = Vector((max(p[i] for p in points) for i in range(3)))
    return low, high


def fit_model(model, template, options):
    if options["turn"]:
        model.rotation_euler = (0, 0, math.radians(options["turn"]))
        select_only([model])
        bpy.ops.object.transform_apply(rotation=True)
    low, high = world_bounds([model])
    hips = template.world["Bip01"][2, 3] if "Bip01" in template.by_name else 50.0
    height = options["height"] or 2.0 * hips
    scale = height / max(high.z - low.z, 1e-6)
    centre = Vector(((low.x + high.x) / 2, (low.y + high.y) / 2, low.z))
    target = Vector((template.world["Bip01"][0, 3], template.world["Bip01"][1, 3], 0.0)) \
        if "Bip01" in template.by_name else Vector((0, 0, 0))
    model.matrix_world = Matrix.Translation(target) @ Matrix.Scale(scale, 4) @ Matrix.Translation(-centre)
    select_only([model])
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    print("model scaled by %.3f to %.1f units tall" % (scale, height))


def deforming_bones(template):
    names = set()
    for mesh in template.skinned_meshes():
        names.update(mesh["skin"]["links"])
    return {name for name in names if not any(word in name.lower() for word in PHYSICS_BONE_WORDS)}


def arm_angle_of_model(model, side_sign, shoulder):
    """Angle below horizontal of the line from the shoulder to the model's farthest vertex on that side."""
    farthest = max((model.matrix_world @ v.co for v in model.data.vertices),
                   key=lambda p: side_sign * (p.x - shoulder.x))
    reach = abs(farthest.x - shoulder.x)
    return math.degrees(math.atan2(shoulder.z - farthest.z, max(reach, 1e-6)))


def pose_arms_like_model(armature, model):
    """Turns each arm chain of the armature around the front axis to the model's arm angle; True if it moved."""
    moved = False
    bpy.context.view_layer.objects.active = armature
    bpy.ops.object.mode_set(mode="POSE")
    for side, sign in (("L", 1), ("R", -1)):
        upper = armature.pose.bones.get("Bip01 %s UpperArm" % side)
        hand = armature.pose.bones.get("Bip01 %s Hand" % side)
        if upper is None or hand is None:
            continue
        shoulder = armature.matrix_world @ upper.head
        wrist = armature.matrix_world @ hand.head
        template_angle = math.degrees(math.atan2(shoulder.z - wrist.z, abs(wrist.x - shoulder.x)))
        model_angle = arm_angle_of_model(model, sign, shoulder)
        turn = template_angle - model_angle
        print("%s arm: template %.0f, model %.0f degrees below horizontal" % (side, template_angle, model_angle))
        if abs(turn) < ARM_MATCH_MIN_DEGREES:
            continue
        # Raise the whole arm (upper arm and everything below it) around the shoulder, about the front axis.
        front_axis = (armature.matrix_world.inverted().to_3x3() @ Vector((0, 1, 0))).normalized()
        rotation = Matrix.Rotation(math.radians(-turn * sign), 4, front_axis)
        pivot = upper.head.copy()
        upper.matrix = Matrix.Translation(pivot) @ rotation @ Matrix.Translation(-pivot) @ upper.matrix
        bpy.context.view_layer.update()
        print("  %s hand moved from %s to %s" % (side, tuple(round(c, 1) for c in wrist),
                                                tuple(round(c, 1) for c in armature.matrix_world @ hand.head)))
        moved = True
    bpy.ops.object.mode_set(mode="OBJECT")
    return moved


def bind(model, armature, deform):
    for bone in armature.data.bones:
        bone.use_deform = bone.name in deform
    select_only([model, armature], active=armature)
    bpy.ops.object.parent_set(type="ARMATURE_AUTO")
    if not model.vertex_groups:
        sys.exit("automatic weights failed (Blender could not bind the mesh); try a closed, single-piece model")
    limit_to_game_bones(model)


def limit_to_game_bones(model):
    """The game skins a vertex with at most two bones: keep the two strongest weights and renormalise."""
    select_only([model])
    bpy.ops.object.mode_set(mode="WEIGHT_PAINT")
    bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=character_model.BONES_PER_VERTEX)
    bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)
    bpy.ops.object.mode_set(mode="OBJECT")


def bind_with_arm_match(model, armature, deform):
    """Binds in a pose matching the model, then bends the model into the armature's rest pose."""
    helper = armature.copy()
    helper.data = armature.data.copy()
    bpy.context.scene.collection.objects.link(helper)
    if not pose_arms_like_model(helper, model):
        bpy.data.objects.remove(helper, do_unlink=True)
        bind(model, armature, deform)
        return
    # The helper's posed arms become its rest pose; the model is weighted to it there.
    select_only([helper])
    bpy.ops.object.mode_set(mode="POSE")
    bpy.ops.pose.armature_apply(selected=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    bind(model, helper, deform)
    # Pose the helper back into the template's rest pose and keep the bent shape.
    bpy.ops.object.mode_set(mode="OBJECT")
    for bone in sorted(helper.pose.bones, key=lambda b: len(b.parent_recursive)):
        original = armature.data.bones.get(bone.name)
        if original is not None:
            bone.matrix = original.matrix_local.copy()
            bpy.context.view_layer.update()
    select_only([model])
    for modifier in model.modifiers:
        if modifier.type == "ARMATURE":
            bpy.ops.object.modifier_apply(modifier=modifier.name)
    model.parent = None
    bpy.data.objects.remove(helper, do_unlink=True)
    modifier = model.modifiers.new("Armature", "ARMATURE")
    modifier.object = armature
    model.parent = armature
    model.matrix_parent_inverse = armature.matrix_world.inverted()


def evaluated_bounds(objects):
    depsgraph = bpy.context.evaluated_depsgraph_get()
    points = []
    for obj in objects:
        evaluated = obj.evaluated_get(depsgraph)
        points += [evaluated.matrix_world @ v.co for v in evaluated.to_mesh().vertices]
        evaluated.to_mesh_clear()
    low = Vector((min(p[i] for p in points) for i in range(3)))
    high = Vector((max(p[i] for p in points) for i in range(3)))
    return low, high


def render_preview(path, objects):
    scene = bpy.context.scene
    for obj in scene.objects:
        obj.hide_render = obj not in objects
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.render.resolution_x, scene.render.resolution_y = 800, 600
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "TEXTURE"
    low, high = evaluated_bounds(objects)
    centre = (low + high) / 2
    size = max(high - low)
    camera_data = bpy.data.cameras.new("preview")
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = size * 1.1
    camera = bpy.data.objects.new("preview", camera_data)
    scene.collection.objects.link(camera)
    scene.camera = camera
    base, extension = os.path.splitext(path)
    for label, direction in (("front", Vector((0, -1, 0))), ("side", Vector((1, 0, 0)))):
        camera.location = centre + direction * size * 3
        camera.rotation_euler = (-direction).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = "%s_%s%s" % (base, label, extension or ".png")
        bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(camera, do_unlink=True)


def main():
    options = parse_args()
    template = character_model.Model(options["template"])
    exported = os.path.splitext(options["out"])[0] + "_template.glb"
    character_model.export_model(options["template"], exported, textures=False)

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=exported)
    os.remove(exported)
    armature = next(obj for obj in bpy.data.objects if obj.type == "ARMATURE")
    keep = options["keep"]
    for obj in [o for o in bpy.data.objects if o.type == "MESH"]:
        mesh_name = obj.name[:-len(character_model.MESH_SUFFIX)] if obj.name.endswith(
            character_model.MESH_SUFFIX) else obj.name
        replaced = mesh_name not in keep if keep is not None else mesh_name.startswith(REPLACED_BY_DEFAULT)
        if replaced:
            bpy.data.objects.remove(obj, do_unlink=True)

    model = join_model_meshes(import_any(options["model"]))
    fit_model(model, template, options)
    deform = deforming_bones(template)
    if options["arm_match"]:
        bind_with_arm_match(model, armature, deform)
    else:
        bind(model, armature, deform)
    for bone in armature.data.bones:
        bone.use_deform = True
    if options["preview"]:
        render_preview(options["preview"], [model])
    select_only([obj for obj in bpy.data.objects])
    bpy.ops.export_scene.gltf(filepath=options["out"], export_format="GLB", export_skins=True,
                              export_animations=False, use_selection=False)
    print("wrote", options["out"])


main()
