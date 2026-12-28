"""Import physical body hits and configure only the enemy feedback BP templates."""
from pathlib import Path
import unreal as ue

lib = ue.EditorAssetLibrary
edit = ue.MaterialEditingLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
art = '/Game/ReflectionLab/Art/Materials/Enemies'
audio = '/Game/ReflectionLab/Audio/SFX/Combat/EnemyHit'
bp_dir = '/Game/ReflectionLab/Gameplay/Enemies/'
root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
verify = '-VerifyBodyImpact' in ue.SystemLibrary.get_command_line()
names = ['SFX_DummyImpact_%02d' % i for i in range(1, 4)]
bat_names = ['SFX_DummyBat_%02d' % i for i in range(1, 4)]
boss_bat_names = ['SFX_BossBat_%02d' % i for i in range(1, 4)]
all_names = names + bat_names + boss_bat_names
dummy_targets = {'BP_RLEnemyCharacter', 'BP_RLRobotMinion'}
rig = ['Torso', 'Head'] + ['Arm', 'Ram', 'Pad', 'Thigh', 'Shin', 'Foot'] * 2
targets = {
    'BP_RLEnemyCharacter': [],
    'BP_RLExplosionBoss': ['ReactorOptic'],
    'BP_RLDirectionalShieldBoss': ['HoverHull', 'HoverRotor', 'HoverIris', 'HoverLift'],
    'BP_RLOverloadRallyBoss': [f'Impact{piece}{i:02d}' for i, piece in enumerate(rig)],
    'BP_RLCrossReturnBoss': ['TwinBody', 'TwinHead', 'TwinLeftArm', 'TwinRightArm', 'TwinRightFore'],
    'BP_RLRobotBoss': [],
    'BP_RLRobotMinion': [],
}


def build_overlay():
    mat = tools.create_asset('M_EnemyImpact', art, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('used_with_skeletal_mesh', True)

    def node(cls, x, y, **props):
        result = edit.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            result.set_editor_property(k, v)
        return result

    sources = {
        'Hit': node(ue.MaterialExpressionVectorParameter, -820, 10, parameter_name='Contact',
                    default_value=ue.LinearColor(0, 0, 0, 1)),
        'Age': node(ue.MaterialExpressionScalarParameter, -820, 230, parameter_name='ImpactAge', default_value=0.),
        'Surface': node(ue.MaterialExpressionWorldPosition, -820, -200),
    }
    pins = []
    for key in sources:
        pin = ue.CustomInput()
        pin.set_editor_property('input_name', key)
        pins.append(pin)
    code = """
float full = 1.0 - smoothstep(.035, .050, Age);
float tail = 1.0 - smoothstep(.040, .120, Age);
float3 delta = (Surface.xyz - Hit.xyz) * float3(1.,1.,.45);
float contactLight = exp2(-dot(delta,delta)/2450.);
float3 tint = lerp(float3(2.9,1.30,.40),float3(2.5,2.65,2.7),full);
return float4(tint, max(full*.94, contactLight*tail*.93));
"""
    shader = node(ue.MaterialExpressionCustom, -490, -60, description="Contact afterglow",
                  code=code, inputs=pins, output_type=ue.CustomMaterialOutputType.CMOT_FLOAT4)
    for label, source in sources.items():
        assert edit.connect_material_expressions(source, '', shader, label)
    for i, prop in enumerate([ue.MaterialProperty.MP_EMISSIVE_COLOR, ue.MaterialProperty.MP_OPACITY]):
        mask = node(ue.MaterialExpressionComponentMask, -210, -120 + i*185,
                    r=not i, g=not i, b=not i, a=bool(i))
        assert edit.connect_material_expressions(shader, '', mask, '')
        assert edit.connect_material_property(mask, '', prop)
    edit.recompile_material(mat)
    assert lib.save_loaded_asset(mat, False)
    return mat


def audio_assets():
    group_path = audio + '/SC_DummyImpact'
    if not verify:
        tasks = []
        for name in all_names:
            if lib.does_asset_exist(audio + '/' + name):
                continue
            task = ue.AssetImportTask()
            task.set_editor_property('filename', str(root / 'SourceArt/Audio/SFX' / (name + '.wav')))
            task.set_editor_property('destination_path', audio)
            task.set_editor_property('destination_name', name)
            task.set_editor_property('automated', True)
            task.set_editor_property('save', True)
            tasks.append(task)
        if tasks:
            tools.import_asset_tasks(tasks)
        if not lib.does_asset_exist(group_path):
            group = tools.create_asset('SC_DummyImpact', audio, ue.SoundConcurrency, ue.SoundConcurrencyFactory())
            settings = group.get_editor_property('concurrency')
            settings.set_editor_property('max_count', 3)
            settings.set_editor_property('retrigger_time', .026)
            settings.set_editor_property('resolution_rule', ue.MaxConcurrentResolutionRule.PREVENT_NEW)
            group.set_editor_property('concurrency', settings)
            assert lib.save_loaded_asset(group, False)
    group = lib.load_asset(group_path)
    assert group
    sounds = {n: lib.load_asset(audio + '/' + n) for n in all_names}
    for sound in sounds.values():
        assert isinstance(sound, ue.SoundWave)
        if not verify and group not in sound.get_editor_property('concurrency_set'):
            sound.set_editor_property('override_concurrency', False)
            sound.set_editor_property('concurrency_set', [group])
            assert lib.save_loaded_asset(sound, False)
        assert group in sound.get_editor_property('concurrency_set')
    return sounds


def main():
    dirty = {p.get_name() for p in ue.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    touched = {bp_dir + n for n in targets} | {audio + '/' + n for n in all_names}
    assert not dirty.intersection(touched | {art + '/M_EnemyImpact', audio + '/SC_DummyImpact'})
    overlay = art + '/M_EnemyImpact'
    if not lib.does_asset_exist(overlay) and not verify:
        build_overlay()
    mat = lib.load_asset(overlay)
    assert mat and 'ImpactAge' in map(str, edit.get_scalar_parameter_names(mat))
    assert 'Contact' in map(str, edit.get_vector_parameter_names(mat))
    assets = audio_assets()
    sounds = [assets[n] for n in names]
    dummy_bat = [assets[n] for n in bat_names]
    boss_bat = [assets[n] for n in boss_bat_names]
    for name, parts in targets.items():
        bp = lib.load_asset(bp_dir + name)

        def template():
            return ue.get_default_object(bp.generated_class()).get_component_by_class(ue.RLEnemyFeedbackComponent)

        fb = template()
        bat = dummy_bat if name in dummy_targets else boss_bat
        if not verify and (fb.get_editor_property('impact_overlay') != mat or
                           list(fb.get_editor_property('impact_surfaces')) != list(map(ue.Name, parts)) or
                           list(fb.get_editor_property('body_hit_sounds')) != sounds or
                           list(fb.get_editor_property('bat_hit_sounds')) != bat):
            assert fb.get_editor_property('impact_overlay') in (None, mat), name
            assert list(fb.get_editor_property('body_hit_sounds')) in ([], sounds), name
            # The explosion boss inherits BP_RLEnemyCharacter's new defaults on first setup.
            inherited = dummy_bat if name == 'BP_RLExplosionBoss' else bat
            assert list(fb.get_editor_property('bat_hit_sounds')) in ([], bat, inherited), name
            bp.modify()
            fb.modify()
            fb.set_editor_property('impact_surfaces', parts)
            fb.set_editor_property('body_hit_sounds', sounds)
            fb.set_editor_property('bat_hit_sounds', bat)
            fb.set_editor_property('impact_overlay', mat)
            ue.BlueprintEditorLibrary.compile_blueprint(bp)
            assert lib.save_loaded_asset(bp, False)
            fb = template()
        assert fb.get_editor_property('impact_overlay') == mat, name
        assert list(fb.get_editor_property('body_hit_sounds')) == sounds, name
        assert list(fb.get_editor_property('bat_hit_sounds')) == bat, name
        actual = list(fb.get_editor_property('impact_surfaces'))
        assert actual == list(map(ue.Name, parts)), (name, actual, parts)
        print('IMPACT_VERIFIED', name, len(parts), len(sounds), 'bat', [s.get_name() for s in bat])
    print('IMPACT_COMPLETE', 'verify' if verify else 'setup')


main()
