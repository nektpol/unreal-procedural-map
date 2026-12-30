"""Run in fresh development PIE. Exercise regional routing on both sides of the origin."""
from pathlib import Path
import json
import math
import runpy
import unreal as u

folder = Path(__file__).parent
grid = runpy.run_path(str(folder/"verify_hydrology_grid.py"))


def record(c):
    return (c.downstream_step.x,c.downstream_step.y,c.watershed_outlet.x,c.watershed_outlet.y,
            c.path,c.downhill_grade,c.contributing_cells,c.catchment_km2,c.runoff_km2,c.potential_channel)


class DrainageRun(grid["RegionRun"]):
    def check(self,g):
        d = self.manager.hydrology_library.drainage
        n = g.cells_per_region
        area = (g.spacing_cm / 100000.)**2
        summary = g.get_drainage_summary()
        assert summary and g.read_drainage_cell(n,0) is None
        cells = {}
        incoming = {}
        heights = {}
        counts = {}
        terminal = 0
        runoff = 0.
        exits = sinks = candidates = 0
        for y in range(n):
            if y%4==0:
                yield
            for x in range(n):
                pos,s = g.read_grid_node(x,y)
                key = x,y
                heights[key] = s.altitude_meters
                local = area*(1-d.rainfall_influence*(1-s.precipitation))*d.runoff_coefficient*(1-d.evaporation)
                incoming[key] = incoming.get(key,0.)+local
                runoff += local
                c = g.read_drainage_cell(x,y)
                cells[key] = record(c)
                dx,dy,ox,oy = cells[key][:4]
                assert max(abs(dx),abs(dy)) <= 1
                assert d.allow_diagonal_flow or not (dx and dy)
                assert 0<=ox<n and 0<=oy<n
                dest = x+dx,y+dy
                assert abs(c.catchment_km2-c.contributing_cells*area)<1e-8
                assert c.potential_channel == (c.runoff_km2*d.river_density >= d.minimum_catchment_km2)
                candidates += int(c.potential_channel)
                if c.path == u.PWGFlowPath.INTERNAL:
                    assert dest!=key and all(0<=v<n for v in dest)
                    incoming[dest] = incoming.get(dest,0.)+c.runoff_km2
                    counts[dest] = counts.get(dest,0)+c.contributing_cells
                else:
                    terminal += c.contributing_cells
                    assert key == (ox,oy)
                    if c.path == u.PWGFlowPath.REGION_EXIT:
                        exits += 1
                        assert any(v<0 or v>=n for v in dest)
                        target = pos + u.Vector2D(dx*g.spacing_cm,dy*g.spacing_cm)
                        assert self.manager.sample_natural_hydrology(target).altitude_meters < heights[key]
                    else:
                        sinks += 1
                        assert dest==key
        for key,(dx,dy,ox,oy,path,grade,num,_,flow,_) in cells.items():
            assert counts.get(key,0)+1 == num
            assert math.isclose(incoming[key],flow,rel_tol=1e-7,abs_tol=1e-10)
            if path == u.PWGFlowPath.INTERNAL:
                dest = key[0]+dx,key[1]+dy
                assert cells[dest][2:4] == (ox,oy)
                assert heights[dest]<=heights[key] and grade>=0
        assert terminal == n*n
        assert (exits,sinks,candidates)==(summary.exit_count,summary.sink_count,summary.potential_channel_cells)
        assert math.isclose(runoff,summary.generated_runoff_km2,rel_tol=1e-7)
        assert math.isclose(runoff,summary.sink_runoff_km2+summary.exit_runoff_km2,rel_tol=1e-7)
        u.log(f"HY03 region={g.region.x},{g.region.y} cells={terminal} exits={exits} sinks={sinks} candidates={candidates} runoff={runoff:.6f}")
        return cells

    def test(self):
        yield from self.ready()
        a = yield from self.fetch(-1,-1)
        cells = yield from self.check(a)
        a.cancel_grid()
        other = yield from self.fetch(0,0)
        yield from self.check(other)
        other.cancel_grid()
        x,y = self.cfg["road_probe"]
        before = self.loaded(x,y)
        self.add(["road"])
        yield from self.ready()
        assert abs(self.loaded(x,y)-before)>self.cfg["height_tolerance_cm"]
        again = yield from self.fetch(-1,-1)
        for j in range(again.cells_per_region):
            if j%4==0:
                yield
            for i in range(again.cells_per_region):
                assert cells[i,j] == record(again.read_drainage_cell(i,j))
        again.cancel_grid()
        self.clear()
        yield from self.ready()
        assert abs(self.loaded(x,y)-before)<self.cfg["height_tolerance_cm"]
        u.log(f"HY03 road invariant={len(cells)}")


if __name__ == "__main__":
    run = DrainageRun(json.loads((folder/"TM_12.json").read_text(encoding="utf-8")), "test")
    run.start_run()
