"""Create the enemy wind-up material and link only the two ordinary shooter blueprints."""
import unreal as ue

assets = ue.EditorAssetLibrary
edit = ue.MaterialEditingLibrary
folder = "/Game/ReflectionLab/Art/Materials/Enemies"
name = "M_MuzzleCharge"
path = folder + "/" + name
targets = ["BP_RLEnemyCharacter", "BP_RLRobotMinion"]
prop = "shot_charge_material"
args = ue.SystemLibrary.get_command_line().split()
verify = "-VerifyShotCharge" in args
rebuild = "-RebuildShotCharge" in args


def build(mat):
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_ALPHA_COMPOSITE)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    def node(cls, x, y, **fields):
        item = edit.create_material_expression(mat, cls, x, y)
        for field, value in fields.items():
            item.set_editor_property(field, value)
        return item

    # Camera-facing, in world units. The attack supplies normalized time, including pauses.
    shader = """
float2 p = 2.0 * UVs - 1.0;
float r = length(p);
float aa = max(0.012, fwidth(r) * 0.65);
float t = saturate(Progress);
float pulse = smoothstep(0.50, 1.0, t);
float radius = lerp(0.068, 0.165, t);
float angle = atan2(p.y, p.x + 0.00001);
float3 tint = Tint.rgb;

// Five tapered rays curl inward with staggered heads, then disappear into the core.
float spoke = (angle + 0.58*r - 0.38*t) * (5.0 / 6.2831853);
float id = floor(spoke + 0.5);
float across = abs(frac(spoke + 0.5) - 0.5) * r * 1.25664;
float offset = 0.10 * cos(id * 2.513274);
float head = lerp(0.71 + offset, 0.02, saturate(t * 1.17));
float trail = saturate(1.0 - (r-head) / (0.28 + offset*0.5));
float width = 0.031 * trail;
float rays = (1.0-smoothstep(width-aa, width+aa, across)) * trail
    * smoothstep(head-aa, head+aa, r) * (1.0-pulse);

// A broken rim contracts around a hot center. The dark saturated edge survives floor glare.
float arcR = lerp(0.81, 0.16, t);
float arcs = (1.0-smoothstep(0.01, 0.022+aa, abs(r-arcR)))
    * smoothstep(0.05,0.55,cos(angle*3.0 + t*2.2)) * (1.0-pulse);
float edge = 1.0-smoothstep(radius+.024-aa, radius+.024+aa, r);
float core = 1.0-smoothstep(radius-aa, radius+aa, r);
float white = 1.0-smoothstep(0.0, radius*.82+aa, r);
float glow = exp2(-r*r*lerp(31.0,14.0,t));
float2 q = abs(p);
float flash = exp2(-min(q.x,q.y)*60.0 - max(q.x,q.y)*5.0) * pulse;
float3 light = tint * (edge*.14 + core*2.4 + glow*(.40+.84*pulse) + rays*5.2 + arcs*1.9);
light += lerp(tint, float3(1,1,.92), .82) * (white*(5.5+6.0*pulse) + flash*5.0);
return float4(light, saturate(edge*.95 + glow*.15 + rays + arcs*.7));
"""
    sources = {
        "UVs": node(ue.MaterialExpressionTextureCoordinate, -850, -180),
        "Progress": node(ue.MaterialExpressionScalarParameter, -850, 20,
                         parameter_name="Charge", default_value=.42),
        "Tint": node(ue.MaterialExpressionVectorParameter, -850, 240,
                     parameter_name="ChargeColor", default_value=ue.LinearColor(1, .105, .012, 1)),
    }
    pins = []
    for label in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", label)
        pins.append(pin)
    effect = node(ue.MaterialExpressionCustom, -550, 0, code=shader, inputs=pins,
                  output_type=ue.CustomMaterialOutputType.CMOT_FLOAT4, description="Muzzle convergence")
    for label, source in sources.items():
        assert edit.connect_material_expressions(source, "", effect, label)
    for index, output in enumerate([ue.MaterialProperty.MP_EMISSIVE_COLOR, ue.MaterialProperty.MP_OPACITY]):
        mask = node(ue.MaterialExpressionComponentMask, -230, 180*index,
                    r=not index, g=not index, b=not index, a=bool(index))
        assert edit.connect_material_expressions(effect, "", mask, "")
        assert edit.connect_material_property(mask, "", output)
    edit.recompile_material(mat)
    assert assets.save_loaded_asset(mat, False)


def run():
    if ue.EditorLoadingAndSavingUtils.get_dirty_content_packages():
        raise RuntimeError("Use a clean editor session")
    blueprints = [assets.load_asset("/Game/ReflectionLab/Gameplay/Enemies/" + bp) for bp in targets]
    for bp in blueprints:
        current = ue.get_default_object(bp.generated_class()).get_editor_property(prop)
        if current and current.get_path_name().split(".")[0] != path:
            raise RuntimeError("Different charge material assigned on " + bp.get_name())
    if assets.does_asset_exist(path):
        mat = assets.load_asset(path)
        if rebuild and not verify:
            edit.delete_all_material_expressions(mat)
            build(mat)
    elif not verify:
        mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
        build(mat)
    else:
        raise RuntimeError("Missing " + path)
    for bp in blueprints:
        default = ue.get_default_object(bp.generated_class())
        if not verify and default.get_editor_property(prop) != mat:
            default.set_editor_property(prop, mat)
            ue.BlueprintEditorLibrary.compile_blueprint(bp)
            assert assets.save_loaded_asset(bp, False)
        assert ue.get_default_object(bp.generated_class()).get_editor_property(prop) == mat
        print("SHOT_CHARGE_VERIFIED", bp.get_name(), mat.get_path_name())


run()
