"""Run in development PIE with hydrology initially disabled."""
from pathlib import Path
import json
import runpy
import unreal as u

folder = Path(__file__).parent
CarvingRun = runpy.run_path(str(folder/"verify_river_carving.py"))["CarvingRun"]


class WaterRun(CarvingRun):
    def test(self):
        yield from self.ready()
        manager = self.manager
        assert not manager.enable_hydrology
        manager.clear_hydrology_cache()
        grid = self.request(0, False)
        yield from self.wait_grid(grid)
        try:
            manager.enable_hydrology = True
            manager.generate_terrain_chunks()
            yield from self.published()
            mesh, = manager.get_components_by_class(u.ProceduralMeshComponent)
            assert mesh.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION
            first = grid.sample_river_section(0, 0)
            def vertices():
                return u.ProceduralMeshLibrary.get_section_from_procedural_mesh(mesh, 0)[0]
            river_vertices = sum(2*(grid.get_river_path_info(i)[1]+1)
                                 for i in range(grid.get_river_network_summary().segment_count))
            total_basins, lakes, _ = grid.get_basin_summary()
            basins = [grid.read_basin(i) for i in range(total_basins)]
            wet = [b for b in basins if str(b.lake_id) != "None"]
            assert len(wet) == lakes
            lake_vertices = 4*sum(round(b.area_m2/(grid.spacing_cm*.01)**2) for b in wet)
            total_vertices = sum(len(u.ProceduralMeshLibrary.get_section_from_procedural_mesh(mesh,i)[0])
                                 for i in range(mesh.get_num_sections()))
            assert total_vertices == river_vertices+lake_vertices,(total_vertices,river_vertices,lake_vertices)
            u.log(f"HY10 verified {river_vertices} river vertices and {lake_vertices} lake vertices across {lakes} lakes")
            points = vertices()
            p = points[0]
            assert abs(p.z-first.water_level_cm)<.2 and abs(p.x-first.left_edge_cm.x)<.2
            assert abs(p.y-first.left_edge_cm.y)<.2
            def verify_materials():
                profiles = {d.appearance for d in list(manager.hydrology_library.rivers) + list(manager.hydrology_library.lakes)}
                def matches(mid, profile):
                    if mid.get_editor_property("parent") != profile.material:
                        return False
                    if mid.get_vector_parameter_value("ShallowWaterColor") != profile.shallow_color:
                        return False
                    if mid.get_vector_parameter_value("DeepWaterColor") != profile.deep_color:
                        return False
                    for name, scale in (("WaveSpeedA X",profile.flow_animation_scale),("FoamOpacity",profile.foam_strength)):
                        base = u.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(profile.material,name)
                        if abs(mid.get_scalar_parameter_value(name)-base*scale)>1e-5:
                            return False
                    return abs(mid.get_scalar_parameter_value("CurrentAnimationScale")-profile.flow_animation_scale)<1e-5
                found = set()
                for index in range(mesh.get_num_sections()):
                    mid = mesh.get_material(index)
                    assert isinstance(mid,u.MaterialInstanceDynamic)
                    selected = next(profile for profile in profiles if matches(mid,profile))
                    found.add(selected)
                assert len(found) == mesh.get_num_sections() and len(found)>=2
                return sorted(profile.get_name() for profile in found)
            appearances = verify_materials()
            yield from self.ready()
            chunks = u.GameplayStatics.get_all_actors_of_class(self.world,u.PWGTerrainChunk)
            ocean_materials = {chunk.water_mesh.get_material(0) for chunk in chunks if chunk.water_mesh.is_visible()}
            ocean_materials.discard(None)
            if ocean_materials:
                coast, = ocean_materials
                profile = manager.hydrology_library.ocean.appearance
                assert isinstance(coast,u.MaterialInstanceDynamic) and coast.get_editor_property("parent")==profile.material
                assert coast.get_vector_parameter_value("DeepWaterColor")==profile.deep_color
                u.log("HY11 verified streamed coastal chunks share their ocean appearance instance")
            expected = [(v.x,v.y,v.z) for v in points]
            manager.rebuild_river_carving()
            yield from self.published()
            assert expected == [(v.x,v.y,v.z) for v in vertices()]
            assert verify_materials() == appearances
            u.log(f"HY11 verified appearance parameters before and after rebuild for {appearances}")
            u.log(f"HY10 verified {mesh.get_num_sections()} sections, first section has {len(points)} vertices, first water Z {p.z} cm")
            manager.clear_river_carving()
            assert mesh.get_num_sections() == 0
        finally:
            manager.enable_hydrology = False
            manager.clear_river_carving()


if __name__ == "__main__":
    run = WaterRun(json.loads((folder/"TM_12.json").read_text()), "test")
    run.start_run()
