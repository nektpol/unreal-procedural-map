"""Run in fresh development PIE. Exercise a nine-region solve, seam ownership and cache lifetime."""
from pathlib import Path
import json
import runpy
import time
import unreal as u

folder = Path(__file__).parent
river = runpy.run_path(str(folder/"verify_river_network.py"))
xy = river["xy"]


class ConnectedRun(river["RiverRun"]):
    def wait_grid(self,g):
        deadline = time.perf_counter()+self.cfg["timeout_seconds"]
        while g.get_grid_state()==u.PWGGridState.PENDING:
            assert time.perf_counter()<deadline
            yield
        assert g.get_grid_state()==u.PWGGridState.READY

    def request(self,c,hit):
        g,msg = self.manager.request_connected_hydrology_grid(u.IntPoint(c,c))
        assert g,msg
        assert g.cache_hit==hit,(c,hit,g.cache_hit)
        return g

    def verify(self,g):
        d = self.manager.hydrology_library.drainage
        rows = yield from self.inspect(g,d.minimum_river_length_meters,d.full_flow_runoff_km2)
        n,s = g.cells_per_region,g.region_stride
        b,l,summary = g.get_basin_summary()
        seams = []
        crossings = 0
        for line in range(s,n,s):
            for t in range(n):
                if t%12==0:
                    yield
                for x,y in [(line,t),(line-1,t),(t,line),(t,line-1)]:
                    k = u.IntPoint(x,y)
                    r,p = g.grid_to_region_cell(k)
                    assert g.region_to_grid_cell(r,p)==k
                    pos,node = g.read_grid_node(x,y)
                    assert self.manager.locate_hydrology_region(pos)==r
                    assert node.altitude_meters==self.manager.sample_natural_hydrology(pos).altitude_meters
                    c = g.read_basin_cell(x,y)
                    f = c.flow
                    dest = u.IntPoint(x+f.downstream_step.x,y+f.downstream_step.y)
                    if f.path==u.PWGFlowPath.INTERNAL and g.grid_to_region_cell(dest)[0]!=r:
                        down = g.read_basin_cell(dest.x,dest.y).flow
                        assert down.contributing_cells>f.contributing_cells
                        assert down.runoff_km2>=f.runoff_km2 and down.watershed_outlet==f.watershed_outlet
                        crossings += 1
                    seams.append((c.basin_index,c.surface_elevation_meters,xy(dest),f.runoff_km2,f.contributing_cells))
        links = 0
        for row in rows:
            x,y,tx,ty,j = row[:5]
            if j>=0 and (x//s,y//s)!=(tx//s,ty//s):
                assert g.find_river_segment(tx,ty)==j
                links += 1
        assert crossings>0 and summary.generated_runoff_km2>0
        u.log(f"HY06 seam probes={len(seams)} flow crossings={crossings} river links={links} basins={b} lakes={l}")
        return rows,seams

    def test(self):
        yield from self.ready()
        m = self.manager
        prev = m.hydrology_library
        m.clear_hydrology_cache()
        a = self.request(0,False)
        b = self.request(0,True)
        a.cancel_grid()
        yield from self.wait_grid(b)
        assert b.region==u.IntPoint(-1,-1) and b.cells_per_region==3*b.region_stride
        reference = yield from self.verify(b)
        b.cancel_grid()
        warm = self.request(0,True)
        assert warm.get_grid_state()==u.PWGGridState.READY
        m.clear_hydrology_cache()
        assert warm.get_basin_summary()
        warm.cancel_grid()
        x,y = self.cfg["road_probe"]
        before = self.loaded(x,y)
        self.add(["road"])
        yield from self.ready()
        assert abs(self.loaded(x,y)-before)>self.cfg["height_tolerance_cm"]
        again = self.request(0,False)
        yield from self.wait_grid(again)
        assert reference==(yield from self.verify(again))
        again.cancel_grid()
        self.clear()
        yield from self.ready()
        assert abs(self.loaded(x,y)-before)<self.cfg["height_tolerance_cm"]
        self.request(0,True).cancel_grid()
        m.clear_hydrology_cache()

        # Use transient definitions for pressure, eviction and invalidation probes.
        lib = u.new_object(u.PWGHydrologyLibrary)
        gen = u.new_object(u.PWGHydrologyGeneration)
        dr = u.new_object(u.PWGHydrologyDrainage)
        gen.max_cached_grids = 2
        gen.cells_per_region = 25
        gen.prefetch_rings = 1
        lib.generation,lib.drainage,lib.rivers,lib.lakes = gen,dr,prev.rivers,prev.lakes
        try:
            m.hydrology_library=lib
            for v,hit in [(0,False),(1,False),(0,True),(2,False),(0,True),(1,False)]:
                g = self.request(v,hit)
                yield from self.wait_grid(g)
                g.cancel_grid()
            dr.minimum_river_length_meters = 0.
            dr.minimum_catchment_km2 = .005
            g = self.request(1,False)
            yield from self.wait_grid(g)
            dense = yield from self.verify(g)
            assert any(row[4]>=0 and (row[0]//25,row[1]//25)!=(row[2]//25,row[3]//25) for row in dense[0])
            g.cancel_grid()
            # Same footprint as one larger grid, no internal subdivision.
            gen.prefetch_rings = 0
            gen.cells_per_region = 75
            g = self.request(0,False)
            yield from self.wait_grid(g)
            assert dense[0]==(yield from self.inspect(g,0.,dr.full_flow_runoff_km2))
            g.cancel_grid()
            gen.max_cached_grids = 0
            for _ in range(2):
                g = self.request(0,False)
                yield from self.wait_grid(g)
                g.cancel_grid()
            gen.cache_budget_mi_b = 1
            g,msg = m.request_connected_hydrology_grid(u.IntPoint(0,0))
            assert not g and 'budget' in msg
        finally:
            m.hydrology_library=prev
            m.clear_hydrology_cache()
        u.log("HY06 cache reuse, independent cancellation, eviction, invalidation, disabled cache, budget and road checks passed")


if __name__ == "__main__":
    run = ConnectedRun(json.loads((folder/"TM_12.json").read_text(encoding="utf-8")), "test")
    run.start_run()
