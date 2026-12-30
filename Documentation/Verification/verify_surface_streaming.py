"""Run in the development PIE world through Unreal Python."""
from pathlib import Path
import unreal as u

baseline = None
count = 0


def surface_check(manager, chunk, lod, x):
    global baseline, count
    library = manager.get_editor_property('surface_library')
    slices = library.get_editor_property('built_slices')

    def check(c, side):
        mid = c.get_editor_property('terrain_mesh').get_material(0)
        assert mid.get_editor_property('parent') == manager.get_editor_property('surface_material')
        for param, attr in [('PWGColor','base_color_array'), ('PWGNormal','normal_array'), ('PWGARH','packed_arh_array')]:
            assert mid.get_texture_parameter_value(param) == library.get_editor_property(attr)
        assert mid.get_texture_parameter_value('PWGGrid')
        cells = int(mid.get_scalar_parameter_value('PWGCells'))
        assert cells == 32
        samples = []
        for i in range(cells+1):
            values = c.sample_surface_blend(u.Vector2D(side, -12000+i*24000/cells))
            assert values and abs(sum(v.weight for v in values)-1) < 1e-5
            for v in values:
                pair = slices[v.surface_id]
                assert (v.primary_slice,v.secondary_slice) == (pair.primary,pair.secondary)
            samples.append([(str(v.surface_id),v.surface_index,v.weight) for v in values])
        return samples

    side = -1 if x < 0 else 1
    neighbour = manager.get_chunk_at_coordinate(u.IntPoint(side,0))
    edge = check(chunk,side*12000)
    assert edge == check(neighbour,side*12000), 'surface border mismatch'
    if side == 1:
        if baseline is None:
            baseline = edge
        assert edge == baseline, 'origin changed after LOD or recycling'
    count += len(edge)
    u.log('Surface08 verified LOD=%d pairs=%d' % (lod,count))


script = Path(__file__).with_name('verify_biome_streaming.py')
exec(compile(script.read_text(), str(script), 'exec'), {'surface_check':surface_check})
