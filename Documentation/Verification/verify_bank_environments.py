"""Run in development PIE at the origin. Checks published profiles, budgets and restoration."""
from pathlib import Path
import json
import runpy
import time
import unreal as u

folder = Path(__file__).parent
CarvingRun = runpy.run_path(str(folder/"verify_river_carving.py"))["CarvingRun"]


class BankRun(CarvingRun):
    def test(self):
        yield from self.ready()
        manager = self.manager
        library = manager.hydrology_library
        grass = self.params.grass_definition
        assert not manager.enable_hydrology
        manager.clear_hydrology_cache()
        grid = self.request(0,False)
        yield from self.wait_grid(grid)
        probes = {}
        section = grid.sample_river_section(0,.5)
        river = library.find_water_definition(section.river_id)
        probes["river"] = section.center_cm, river.environment
        for y in range(grid.cells_per_region):
            if y%8==0:
                yield
            for x in range(grid.cells_per_region):
                cell = grid.read_basin_cell(x,y)
                if cell.sea_connected and "coast" not in probes:
                    probes["coast"] = grid.read_grid_node(x,y)[0],library.ocean.environment
                if cell.basin_index>=0 and "lake" not in probes:
                    basin = grid.read_basin(cell.basin_index)
                    lake = library.find_water_definition(basin.lake_id)
                    if lake:
                        probes["lake"] = grid.read_grid_node(x,y)[0],lake.environment
                if len(probes)==3:
                    break
            if len(probes)==3:
                break
        assert len(probes)==3
        def readings():
            return {key:(self.reg.sample_environment_mask(xy).wetness,
                         self.reg.is_foliage_suppressed(xy,grass)) for key,(xy,_) in probes.items()}
        before = readings()
        try:
            manager.enable_hydrology = True
            manager.rebuild_river_carving()
            yield from self.published()
            first = readings()
            for key,(_,profile) in probes.items():
                wet,clear = first[key]
                assert wet>=profile.moisture_strength-1e-5 and wet>before[key][0],(key,wet)
                assert clear and not before[key][1],key
            manager.rebuild_river_carving()
            yield from self.published()
            assert readings()==first
            temp = u.new_object(u.PWGHydrologyLibrary)
            temp.generation,temp.rivers,temp.lakes,temp.ocean = library.generation,library.rivers,library.lakes,library.ocean
            temp.drainage = u.new_object(u.PWGHydrologyDrainage)
            temp.drainage.max_bank_spans = 0
            temp.drainage.generate_water_geometry = False
            manager.hydrology_library = temp
            revision = self.reg.get_modifier_revision()
            manager.rebuild_river_carving()
            deadline = time.perf_counter()+self.cfg["timeout_seconds"]
            while manager.river_carving_pending:
                assert time.perf_counter()<deadline
                yield
            assert "bank span budget" in manager.river_carving_error,manager.river_carving_error
            assert readings()==first and revision==self.reg.get_modifier_revision()
            temp.drainage.max_bank_spans = library.drainage.max_bank_spans
            manager.rebuild_river_carving()
            yield from self.published()
            assert readings()==first
            manager.clear_river_carving()
            assert readings()==before
            u.log(f"HY12 verified wetness and foliage {first}, stable rebuild, atomic rejection, geometry disabled and clear")
        finally:
            manager.hydrology_library = library
            manager.enable_hydrology = False
            manager.clear_river_carving()


if __name__ == "__main__":
    run = BankRun(json.loads((folder/"TM_12.json").read_text()), "test")
    run.start_run()
