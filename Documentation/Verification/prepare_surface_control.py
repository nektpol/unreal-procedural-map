"""Run once outside PIE. Creates four unsaved benchmark-only assets."""
import unreal as u

folder = '/Game/PWGSurface08Scratch'
assert not u.EditorAssetLibrary.does_directory_exist(folder)
current = u.load_asset('/ProceduralWorldGeneration/Surfaces/DA_PWG_Stylized')
factory = u.DataAssetFactory()
factory.set_editor_property('data_asset_class', u.PWGSurfaceLibrary)
control = u.AssetToolsHelpers.get_asset_tools().create_asset('DA_S08Six',folder,u.PWGSurfaceLibrary,factory)
assert control
pairs = {
    'TemperateGrassland':('Grass','Grass_Yellow'), 'TemperateWoodland':('Grass','Sediment'),
    'DryGrassland':('Grass_Yellow','Sand'), 'Desert':('Sand','Gravel'),
    'Tropical':('Grass_bamboo','Grass'), 'Taiga':('Grass','Gravel'),
    'Tundra':('Grass','Sediment'), 'Alpine':('Gravel',None)
}


def layer(name):
    result = u.PWGSurfaceTextures()
    if name:
        path = '/ProceduralWorldGeneration/Materials/Textures/T_'+name
        result.set_editor_property('base_color',u.load_asset(path))
        assert result.base_color
        normal = 'Grass' if name.startswith('Grass') else name
        result.set_editor_property('normal',u.load_asset('/ProceduralWorldGeneration/Materials/Textures/T_'+normal+'_n'))
        assert result.normal
    return result


defs = {}
for key, names in pairs.items():
    source = current.get_editor_property('surfaces')[key]
    target = u.new_object(u.PWGSurfaceDefinition,outer=control)
    for prop in ('tile_size rotation_degrees normal_strength patch_size variation_strength '
                 'low_patch_tint high_patch_tint blend_sharpness height_blend_strength '
                 'rock_start_degrees rock_full_degrees snow_retention wetness_response').split():
        target.set_editor_property(prop, source.get_editor_property(prop))
    target.set_editor_property('primary',layer(names[0]))
    target.set_editor_property('secondary',layer(names[1]))
    defs[key] = target
control.set_editor_property('surfaces',defs)
control.set_editor_property('fallback',defs['TemperateGrassland'])
control.set_editor_property('array_resolution',1024)
control.build_texture_arrays()
report = control.get_editor_property('array_build_report')
assert 'Built: 8 surfaces, 6 aligned slices' in report, report
u.log('Surface08 control '+report)
