"""Build the procedural impact decal and bind the shared presentation asset on BP_RLGameMode."""
import unreal as ue

assets = ue.EditorAssetLibrary
edit = ue.MaterialEditingLibrary
folder = "/Game/ReflectionLab/Art/Materials/World"
name = "M_LabImpactMark"
path = folder + "/" + name
bp = assets.load_asset("/Game/ReflectionLab/Framework/GameModes/BP_RLGameMode")
defaults = ue.get_default_object(bp.generated_class())
current = defaults.get_editor_property("impact_mark_material")
if current and current.get_path_name().split(".")[0] != path:
    raise RuntimeError("A different impact material is already assigned")
if ue.EditorLoadingAndSavingUtils.get_dirty_content_packages():
    raise RuntimeError("Run in a clean editor session")
if assets.does_asset_exist(path):
    mat = assets.load_asset(path)
    if "-RebuildMarks" not in ue.SystemLibrary.get_command_line().split():
        raise RuntimeError("Use -RebuildMarks to replace the generated material graph")
    edit.delete_all_material_expressions(mat)
else:
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("material_domain", ue.MaterialDomain.MD_DEFERRED_DECAL)


def node(cls, x, y, **fields):
    item = edit.create_material_expression(mat, cls, x, y)
    for field, value in fields.items():
        item.set_editor_property(field, value)
    return item


# UV-space value noise creates a different burn perimeter, soot breakup and hot fissures per impact.
shader = """
struct BurnNoise {
    float hash(float2 p) {
        float3 q = frac(float3(p.xyx) * float3(.1031,.1030,.0973));
        q += dot(q,q.yzx+33.33);
        return frac((q.x+q.y)*q.z);
    }
    float noise(float2 p) {
        float2 k = floor(p), u = frac(p);
        u = u*u*(3.-2.*u);
        return lerp(lerp(hash(k),hash(k+float2(1,0)),u.x),
                    lerp(hash(k+float2(0,1)),hash(k+1.),u.x),u.y);
    }
};
BurnNoise n;
float2 p = UVs*2.-1.;
float2 seed = MarkData.y * float2(91.,163.);
float blast = step(1.5,MarkData.z);
float cyan = step(.5,MarkData.z)*(1.-blast);
float age = max(0.,ClockSec-MarkData.x);
float r = length(p);
float cloud = n.noise(p*3.+seed);
float grit = n.noise(p*15.+seed);
float speck = n.noise(p*49.+seed);
float2 dir = p/max(.03,r);
float ray = n.noise(dir*14.+seed);
float edge = r + (.5-cloud)*.39 + (.5-grit)*.18 + (.5-ray)*.21;
float core = 1.-smoothstep(.09,.53,edge);
float soot = (1.-smoothstep(.18,.96,edge))*(.42+.36*grit+.22*speck);
float coverage = saturate(soot + core*lerp(.6,.22,blast));
float alpha = coverage*(1.-smoothstep(.83,.99,r))*lerp(.97,.77,blast)*MarkData.a;
float heat = 1.-smoothstep(.08,lerp(1.45,3.8,blast),age);
float veins = 1.-smoothstep(.0,.055,abs(grit+.22*cloud-.6));
float glow = heat*heat*(veins*.8 + core*.45)*lerp(2.6,.95,blast);
float3 radiance = lerp(float3(1.,.16,.025),float3(.025,.64,1.),cyan);
return float4(radiance*glow,alpha);
"""
inputs = []
for label in ["UVs", "MarkData", "ClockSec"]:
    pin = ue.CustomInput()
    pin.set_editor_property("input_name", label)
    inputs.append(pin)
effect = node(ue.MaterialExpressionCustom, -640, 300, code=shader, inputs=inputs,
              output_type=ue.CustomMaterialOutputType.CMOT_FLOAT4, description="Heat and carbon")
sources = [(ue.MaterialExpressionTextureCoordinate, "", "UVs"),
           (ue.MaterialExpressionDecalColor, "RGBA", "MarkData"),
           (ue.MaterialExpressionTime, "", "ClockSec")]
for i, (cls, channel, label) in enumerate(sources):
    assert edit.connect_material_expressions(node(cls, -1130, i*220), channel, effect, label)
for n, prop in enumerate([ue.MaterialProperty.MP_EMISSIVE_COLOR, ue.MaterialProperty.MP_OPACITY]):
    mask = node(ue.MaterialExpressionComponentMask, -300, 330+n*180, r=not n, g=not n, b=not n, a=bool(n))
    assert edit.connect_material_expressions(effect, "", mask, "")
    assert edit.connect_material_property(mask, "", prop)
base = node(ue.MaterialExpressionConstant3Vector, -300, -210, constant=ue.LinearColor(.014,.011,.01))
rough = node(ue.MaterialExpressionConstant, -300, 30, r=.89)
assert edit.connect_material_property(base, "", ue.MaterialProperty.MP_BASE_COLOR)
assert edit.connect_material_property(rough, "", ue.MaterialProperty.MP_ROUGHNESS)
edit.recompile_material(mat)
assert assets.save_loaded_asset(mat, False)
if not current:
    defaults.set_editor_property("impact_mark_material", mat)
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    assert assets.save_loaded_asset(bp, False)
assert ue.get_default_object(bp.generated_class()).get_editor_property("impact_mark_material") == mat
print("MARK material linked", mat.get_path_name())
