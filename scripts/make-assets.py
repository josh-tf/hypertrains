"""Run inside the CSS Unreal Editor: creates Hypertrains' Blueprint classes, icons and MAM research tree.

Each tier's vehicles and buildings are children of the game's (so they keep its hologram, model, animations and behaviour), with our parts as
one more component, plus build menu descriptors, recipes and a research. Names, costs and numbers are set at runtime (Hypertrains.cpp).
"""
import json
import math
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from tiers import BUILDABLE, KINDS, TIERS  # noqa: E402

tools = unreal.AssetToolsHelpers.get_asset_tools()


def blueprint(name, parent_class):
    if parent_class is None:
        raise RuntimeError("Missing parent class for " + name)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent_class)
    asset = tools.create_asset(name, "/Hypertrains", unreal.Blueprint, factory)
    if asset is None:
        raise RuntimeError("Could not create " + name)
    unreal.BlueprintEditorLibrary.compile_blueprint(asset)
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset):
        raise RuntimeError("Could not save " + name)
    return asset


def ours(name):
    return unreal.load_class(None, "/Script/Hypertrains.Hypertrains" + name)


for kind, (prefix, parent) in KINDS.items():
    parent = unreal.EditorAssetLibrary.load_blueprint_class(BUILDABLE + parent)
    for tier in TIERS:
        blueprint(prefix + kind + tier, parent)
        blueprint("Desc_" + kind + tier, ours("VehicleDescriptor" if prefix == "BP_" else "BuildingDescriptor"))
        blueprint("Recipe_" + kind + tier, ours("Recipe"))
for tier in TIERS:
    blueprint("Research_Hypertrains" + tier, ours("Research"))
blueprint("Build_HyperTrainConsole", ours("Console"))
blueprint("Desc_HyperTrainConsole", ours("BuildingDescriptor"))
blueprint("Recipe_HyperTrainConsole", ours("Recipe"))
blueprint("BP_HyperRailcar", unreal.EditorAssetLibrary.load_blueprint_class(BUILDABLE + KINDS["HyperLocomotive"][1]))  # drives as a locomotive does
blueprint("Desc_HyperRailcar", ours("VehicleDescriptor"))
blueprint("Recipe_HyperRailcar", ours("Recipe"))

# The MAM research tree: a column of tiers, Mk.1 at the top, each leading to the next. The node
# data is a Blueprint struct, so it is filled in from text with the game's own field names (as Hyperpipes' make-assets.py). Its
# text and icon are set at runtime.
X, Y = "X_2_3FF107F84D30EB52DD50898C7D2CAD67", "Y_4_F18C5B824136D7759146338CAA496F0A"


def coordinate(column, row):
    return "(%s=%d,%s=%d)" % (X, column, Y, row)


tree = blueprint("ResearchTree_Hypertrains", unreal.FGResearchTree)
tree_class = tree.generated_class()
tree_defaults = unreal.get_default_object(tree_class)
node_class = unreal.EditorAssetLibrary.load_blueprint_class("/Game/FactoryGame/Schematics/Research/BPD_ResearchTreeNode")
nodes = []
COLUMNS = {3: ["Research_Hypertrains" + tier for tier in TIERS]}
for column, researches in COLUMNS.items():
    for row, research in enumerate(researches):
        data = ["Schematic_27_3663A42446FDB4387D0C81AFC23E225B=\"/Script/Engine.BlueprintGeneratedClass'/Hypertrains/%s.%s_C'\"" % (research, research),
                "Coordinates_23_5A3DE6C040C7026EDEA49E9CE8612292=" + coordinate(column, row)]
        if row > 0:
            data.append("Parents_20_7A099B96409362536B743BA1CC77C234=(%s)" % coordinate(column, row - 1))
        if row < len(researches) - 1:
            data.append("ChildrenAndRoads_34_758C9E0D4F09DAF4BBAD309358952A0A=((%s, (Points_10_9533B9104470D8E053E7ACA5C4C9F865=(%s))))"
                        % (coordinate(column, row + 1), coordinate(column, row + 1)))
        node = unreal.new_object(node_class, outer=tree_defaults, name=research.replace("Research_", "Node_"))
        struct = node.get_editor_property("mNodeDataStruct")
        struct.import_text("(" + ",".join(data) + ")")
        node.set_editor_property("mNodeDataStruct", struct)
        if research not in node.get_editor_property("mNodeDataStruct").export_text():
            raise RuntimeError("Research node %s did not take its data" % research)
        nodes.append(node)
unreal.FGResearchTree.set_nodes(tree_class, nodes)
unreal.BlueprintEditorLibrary.compile_blueprint(tree)
# set_nodes doesn't mark the asset dirty, and blueprint() saved it already: save regardless, or the nodes are lost.
if not unreal.EditorAssetLibrary.save_loaded_asset(tree, only_if_is_dirty=False):
    raise RuntimeError("Could not save the research tree")
if len(unreal.FGResearchTree.get_nodes(tree.generated_class())) != len(nodes):
    raise RuntimeError("The research tree lost its nodes")

# Models. Ours are drawn beside the game's own mesh (as Hyperdepot's make-assets.py).
assets = Path(__file__).resolve().parents[1] / "assets"
L = unreal.MaterialEditingLibrary
# make-models.py's TIER_COLOURS (Hyperbelt's), linear; at or below 1, brighter washes out.
TIER_COLOURS = [(40, 215, 255), (255, 170, 30), (255, 50, 200), (70, 255, 90), (255, 60, 45), (150, 90, 255), (255, 255, 255)]


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
        raise RuntimeError("Could not save " + asset.get_name())
    return asset


def vanilla(path):
    asset = unreal.EditorAssetLibrary.load_asset(path)
    if asset is None:
        raise RuntimeError("Missing game asset: " + path)
    return asset


def import_file(path, folder, options=None):
    task = unreal.AssetImportTask()
    task.filename, task.destination_path = str(assets / path), "/Hypertrains/" + folder
    task.automated = task.replace_existing = True
    if options:
        task.options, task.factory = options, unreal.FbxFactory()
    tools.import_asset_tasks([task])
    asset = unreal.EditorAssetLibrary.load_asset("/Hypertrains/%s/%s" % (folder, Path(path).stem))
    if asset is None:
        raise RuntimeError("Import failed: " + path)
    return asset


def light(tier, colour):
    """The game's central storage material with our flat textures, glowing in the tier's colour. Every inherited parameter
    is set on the instance itself: the build gun's materialise effect copies only an instance's own."""
    textures = {}
    for parameter, kind, compression in (("Albedo", "BC", None), ("ReflectionMap", "Refl", unreal.TextureCompressionSettings.TC_MASKS),
                                         ("AOMasks", "AOMasks", unreal.TextureCompressionSettings.TC_MASKS),
                                         ("Normal", "N", unreal.TextureCompressionSettings.TC_NORMALMAP)):
        texture = import_file("T_HypertrainsLight%s_%s.png" % (tier, kind), "Models")
        if compression:
            texture.set_editor_property("srgb", False)
            texture.set_editor_property("compression_settings", compression)
        textures[parameter] = save(texture)
    material = tools.create_asset("MI_HypertrainsLight" + tier, "/Hypertrains/Models", unreal.MaterialInstanceConstant,
                                  unreal.MaterialInstanceConstantFactoryNew())
    parent = vanilla("/Game/FactoryGame/Buildable/Factory/CentralStorage/Material/MI_CentralStorage_01")
    L.set_material_instance_parent(material, parent)
    for kind in ("texture", "scalar", "vector"):
        get = getattr(L, "get_material_instance_%s_parameter_value" % kind)
        put = getattr(L, "set_material_instance_%s_parameter_value" % kind)
        for parameter in getattr(L, "get_%s_parameter_names" % kind)(parent):
            put(material, parameter, get(material, parameter))
    for parameter, texture in textures.items():
        L.set_material_instance_texture_parameter_value(material, parameter, texture)
    L.set_material_instance_vector_parameter_value(material, "Emissive Color", unreal.LinearColor(*((c / 255) ** 2.2 for c in colour), 1.0))
    L.update_material_instance(material)
    return save(material)


factory_material = vanilla("/Game/FactoryGame/-Shared/Material/MI_Factory_Base_01")
decals = vanilla("/Game/FactoryGame/Buildable/-Shared/Material/DecalColor_Masked")
glass = vanilla(BUILDABLE + "Vehicle/Train/Locomotive/Material/MI_TrainGlass")
lights = {tier: light(tier, colour) for tier, colour in zip(TIERS, TIER_COLOURS)}
options = unreal.FbxImportUI()
options.import_mesh = True
options.import_as_skeletal = options.import_materials = options.import_textures = False
options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
options.static_mesh_import_data.combine_meshes = True
options.static_mesh_import_data.auto_generate_collision = False
options.static_mesh_import_data.generate_lightmap_u_vs = False
options.static_mesh_import_data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.new_object(unreal.StaticMeshEditorSubsystem)
reduction = unreal.StaticMeshReductionOptions()
reduction.set_editor_property("auto_compute_lod_screen_size", False)
levels = []
# Unreal's reducer pulls single corners out of a shape, so it bends. These distances keep that under a pixel; models under
# 1,500 triangles stay full, as they bent up close.
for triangles, screen in ((1.0, 1.0), (0.5, 0.15), (0.2, 0.05)):
    level = unreal.StaticMeshReductionSettings()
    level.set_editor_property("percent_triangles", triangles)
    level.set_editor_property("screen_size", screen)
    levels.append(level)
reduction.set_editor_property("reduction_settings", levels)
bounds = {path.stem: json.loads(path.read_text()) for path in (assets / "bounds").glob("*.json")}


def model(name, tier):
    """Imports make-models.py's OBJ and checks it landed where make-models.py built it: the parts' bounds, in the axes of
    the game's mesh (Blender's Y is Unreal's -Y)."""
    mesh = import_file("SM_%s.obj" % name, "Models", options)
    slots = {"factory": factory_material, "light": lights[tier], "decal": decals, "glass": glass}
    for index, slot in enumerate(mesh.static_materials):
        mesh.set_material(index, slots[str(slot.material_slot_name)])
    got = mesh.get_bounds()
    low, high = bounds[name]
    want = [(a + b) / 2 for a, b in zip(low, high)], [(b - a) / 2 for a, b in zip(low, high)]
    want[0][1] = -want[0][1]
    for g, w in ((got.origin, want[0]), (got.box_extent, want[1])):
        if max(abs(a - b) for a, b in zip((g.x, g.y, g.z), w)) > 3:
            raise RuntimeError("%s was imported with the wrong size or axes: %s, wanted centre %s extent %s" % (name, got, *want))
    if mesh.get_num_triangles(0) >= 1500 and editor.set_lods(mesh, reduction) != len(levels):
        raise RuntimeError("Could not make LODs for " + name)
    return save(mesh)


subobjects = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
S = unreal.SubobjectDataBlueprintFunctionLibrary


def component(blueprint, name):
    for handle in subobjects.k2_gather_subobject_data_for_blueprint(blueprint):
        data = subobjects.k2_find_subobject_data_from_handle(handle)
        if str(S.get_variable_name(data)) == name:
            return handle, S.get_object_for_blueprint(data, blueprint)
    return None, None


def root(blueprint):
    for handle in subobjects.k2_gather_subobject_data_for_blueprint(blueprint):
        if S.is_root_component(subobjects.k2_find_subobject_data_from_handle(handle)):
            return handle
    raise RuntimeError(blueprint.get_name() + " has no root component")


# On the building's root, or on the body of a vehicle, which stays still while its bogies turn. Every client makes them with the actor.
for name, prefix, tier in [(kind + tier, prefix, tier) for kind, (prefix, _) in KINDS.items() for tier in TIERS] + [("HyperRailcar", "BP_", "Mk1")]:
    mesh, actor = model(name, tier), unreal.EditorAssetLibrary.load_asset("/Hypertrains/" + prefix + name)
    onto = root(actor)
    body = S.get_object_for_blueprint(subobjects.k2_find_subobject_data_from_handle(onto), actor)
    if prefix == "BP_" and body.get_name() != "VehicleMesh":
        raise RuntimeError("%s has no body to put its parts on, but %s" % (name, body.get_name()))
    handle, reason = subobjects.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=onto, new_class=unreal.StaticMeshComponent, blueprint_context=actor))
    if not S.is_handle_valid(handle):
        raise RuntimeError("Could not add the parts of %s: %s" % (name, reason))
    subobjects.rename_subobject(handle, "HypertrainsParts")
    parts = component(actor, "HypertrainsParts")[1]
    parts.set_editor_property("static_mesh", mesh)
    parts.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE if prefix == "BP_" else unreal.ComponentMobility.STATIC)
    parts.set_editor_property("generate_overlap_events", False)
    parts.set_editor_property("can_ever_affect_navigation", False)
    parts.set_collision_profile_name("NoCollision")
    unreal.BlueprintEditorLibrary.compile_blueprint(actor)
    save(actor)
    if component(actor, "HypertrainsParts")[1].static_mesh != mesh:
        raise RuntimeError(name + " did not keep its parts")

# The Railcar's cabin stands on a low frame, so it is what players hit: two boxes in the game's freight container's own collision profile.
cabin = unreal.EditorAssetLibrary.load_asset("/Hypertrains/Models/SM_HyperRailcar")
editor.remove_collisions(cabin)
geometry, elements = unreal.KAggregateGeom(), []
for x, z, length, width, height in ((0, 365, 1540, 550, 270), (-150, 575, 1140, 420, 170)):
    element = unreal.KBoxElem()
    element.set_editor_property("center", unreal.Vector(x, 0, z))
    for axis, size in zip(("x", "y", "z"), (length, width, height)):
        element.set_editor_property(axis, size)
    elements.append(element)
geometry.set_editor_property("box_elems", elements)
cabin.get_editor_property("body_setup").set_editor_property("agg_geom", geometry)
if editor.get_simple_collision_count(cabin) != len(elements):
    raise RuntimeError("The Railcar did not keep its collision boxes")
save(cabin)
railcar = unreal.EditorAssetLibrary.load_asset("/Hypertrains/BP_HyperRailcar")
component(railcar, "HypertrainsParts")[1].set_collision_profile_name("RailroadVehicle")
unreal.BlueprintEditorLibrary.compile_blueprint(railcar)
save(railcar)
if str(component(railcar, "HypertrainsParts")[1].get_collision_profile_name()) != "RailroadVehicle":
    raise RuntimeError("The Railcar did not keep its collision")

# The console's model is one mesh of ours, with boxes for the build gun, the Use key and the player to hit.
desk = model("HyperTrainConsole", "Mk1")
editor.remove_collisions(desk)
geometry, elements = unreal.KAggregateGeom(), []
for side in (-1, 0, 1):  # the middle and both wings, turned in as in make-models.py's console(): the desk's cabinet, and what slopes up over it
    for y, z, depth, height in ((17, 31, 62, 62), (10, 79, 76, 34), (35, 105, 28, 18)):
        x, turn = side * 24.5, math.radians(26) * side
        element = unreal.KBoxElem()
        # Blender's y is Unreal's -y, so the turn changes sign too
        element.set_editor_property("center", unreal.Vector(side * 64 + math.cos(turn) * x + math.sin(turn) * (y + 28), -(-28 - math.sin(turn) * x + math.cos(turn) * (y + 28)), z)
                                    if side else unreal.Vector(0, -y, z))
        element.set_editor_property("rotation", unreal.Rotator(roll=0, pitch=0, yaw=26 * side))
        for axis, length in zip(("x", "y", "z"), (57 if side else 124, depth, height)):
            element.set_editor_property(axis, length)
        elements.append(element)
geometry.set_editor_property("box_elems", elements)
desk.get_editor_property("body_setup").set_editor_property("agg_geom", geometry)
if editor.get_simple_collision_count(desk) != len(elements):
    raise RuntimeError("The console did not keep its collision boxes")
save(desk)
console = unreal.EditorAssetLibrary.load_asset("/Hypertrains/Build_HyperTrainConsole")
component(console, "Desk")[1].set_editor_property("static_mesh", desk)
unreal.BlueprintEditorLibrary.compile_blueprint(console)
save(console)
if component(console, "Desk")[1].static_mesh != desk:
    raise RuntimeError("The console did not keep its model")


# Build menu icons: the game's, with a tier badge (make-models.py).
def ui_icon(name):
    icon = import_file("icons/T_%s.png" % name, "Icons")
    icon.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    icon.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    icon.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
    icon.set_editor_property("never_stream", True)
    return save(icon)


for name in [kind + tier for kind in KINDS for tier in TIERS] + ["HyperTrainConsole", "HyperRailcar"]:
    descriptor = unreal.EditorAssetLibrary.load_asset("/Hypertrains/Desc_" + name)
    for size, field in ((256, "mSmallIcon"), (512, "mPersistentBigIcon")):
        unreal.get_default_object(descriptor.generated_class()).set_editor_property(field, ui_icon("%s_%d" % (name, size)))
    unreal.BlueprintEditorLibrary.compile_blueprint(descriptor)
    save(descriptor)
    if unreal.get_default_object(descriptor.generated_class()).get_editor_property("mSmallIcon") is None:
        raise RuntimeError("Desc_%s did not keep its icon" % name)
ui_icon("HyperCategory_128")  # the shared Hyper build menu tab: keep the mods' copies alike
unreal.log("Hypertrains: classes, research tree, models and icons created")
