"""Run in fresh development PIE. Validate river topology, ordering, snapshots and road independence."""
import json
import math
from pathlib import Path
import runpy
import time
import unreal as u

folder = Path(__file__).parent
grid = runpy.run_path(str(folder/"verify_hydrology_grid.py"))


def xy(p):
    return p.x,p.y


class RiverRun(grid["RegionRun"]):
    def inspect(self,g,minimum,full):
        summary = g.get_river_network_summary()
        n = summary.segment_count
        assert g.read_river_segment(n) is None and g.find_river_segment(-1,0)==-1
        edges = [g.read_river_segment(i) for i in range(n)]
        counts = [0]*n
        rows = []
        length = 0.
        outlets = sea = lake = exits = 0
        prev = -1
        for i,e in enumerate(edges):
            if i%80==0:
                yield
            x,y = xy(e.from_cell)
            tx,ty = xy(e.to_cell)
            key = y*g.cells_per_region+x
            assert key>prev and g.find_river_segment(x,y)==i
            prev = key
            src = g.read_basin_cell(x,y)
            assert src.flow.potential_channel and not src.sea_connected
            assert xy(src.flow.downstream_step)==(tx-x,ty-y)
            assert e.runoff_km2==src.flow.runoff_km2
            assert math.isclose(e.normalized_flow,min(1.,e.runoff_km2/full),rel_tol=1.e-6)
            assert self.manager.hydrology_library.select_river(e.normalized_flow).water_id==e.river_id
            step = math.hypot(tx-x,ty-y)*g.spacing_cm*.01
            length += step
            distance = step
            if src.basin_index>=0:
                b = g.read_basin(src.basin_index)
                if str(b.lake_id)!="None":
                    assert not b.closed and xy(b.spill_from)==(x,y) and xy(b.spill_to)==(tx,ty)
                    assert e.outlet_basin_index==src.basin_index and not e.upstream_count
                    outlets += 1
            j = e.downstream_index
            target = g.read_basin_cell(tx,ty)
            if j>=0:
                assert e.end_type==u.PWGRiverEnd.CONTINUE_DOWNSTREAM and xy(edges[j].from_cell)==(tx,ty)
                assert edges[j].runoff_km2>=e.runoff_km2
                counts[j] += 1
                distance += edges[j].distance_to_mouth_meters
            elif e.end_type==u.PWGRiverEnd.REGION_EXIT:
                assert target is None
                exits += 1
            elif e.end_type==u.PWGRiverEnd.SEA:
                assert target.sea_connected
                sea += 1
            else:
                assert e.end_type==u.PWGRiverEnd.LAKE and target.basin_index==e.mouth_basin_index>=0
                assert str(g.read_basin(target.basin_index).lake_id)!="None"
                lake += 1
            assert math.isclose(distance,e.distance_to_mouth_meters)
            rows.append((x,y,tx,ty,j,e.upstream_count,e.outlet_basin_index,e.mouth_basin_index,
                         str(e.end_type),str(e.river_id),e.runoff_km2,e.normalized_flow,e.distance_to_mouth_meters))
        assert counts==[e.upstream_count for e in edges]
        assert all(e.distance_to_mouth_meters>=minimum for e in edges if not e.upstream_count)
        assert counts.count(0)==summary.source_count
        assert sum(c>1 for c in counts)==summary.confluence_count
        assert (sea,lake,exits,outlets)==(summary.sea_mouth_count,summary.lake_mouth_count,
                                         summary.region_exit_count,summary.lake_outlet_count)
        assert math.isclose(length,summary.total_length_meters)
        u.log(f"HY05 region={g.region.x} minimum={minimum} segments={n} sources={summary.source_count} joins={summary.confluence_count} outlets={outlets} lake={lake} sea={sea} exits={exits} length={length:.1f}")
        return rows

    def batch(self,regions,stress):
        m = self.manager
        prev = m.hydrology_library
        lib = prev
        if stress:
            lib = u.new_object(u.PWGHydrologyLibrary)
            lib.generation = prev.generation
            lib.lakes = prev.lakes
            lib.rivers = list(reversed(list(prev.rivers)))
            lib.drainage = u.new_object(u.PWGHydrologyDrainage)
            lib.drainage.minimum_catchment_km2 = 0.02
            lib.drainage.minimum_river_length_meters = 0.
        minimum = lib.drainage.minimum_river_length_meters
        full = lib.drainage.full_flow_runoff_km2
        jobs = {}
        try:
            m.hydrology_library = lib
            for v in regions:
                g,err = m.request_hydrology_grid(u.IntPoint(v,v))
                assert g,err
                jobs[v] = g
            if stress:
                lib.drainage.compute_river_network = False
        finally:
            m.hydrology_library = prev
        result = {}
        for v,g in jobs.items():
            deadline = time.perf_counter()+self.cfg["timeout_seconds"]
            while g.get_grid_state()==u.PWGGridState.PENDING:
                assert time.perf_counter()<deadline
                yield
            assert g.get_grid_state()==u.PWGGridState.READY
            result[v] = yield from self.inspect(g,minimum,full)
            g.cancel_grid()
            assert g.get_river_network_summary() is None
        return result

    def test(self):
        yield from self.ready()
        baseline = yield from self.batch([-1,0],False)
        stress = yield from self.batch([-1,0],True)
        assert all(stress.values())
        x,y = self.cfg["road_probe"]
        before = self.loaded(x,y)
        self.add(["road"])
        yield from self.ready()
        assert abs(self.loaded(x,y)-before)>self.cfg["height_tolerance_cm"]
        assert baseline==(yield from self.batch([0,-1],False))
        assert stress==(yield from self.batch([0,-1],True))
        self.clear()
        yield from self.ready()
        assert abs(self.loaded(x,y)-before)<self.cfg["height_tolerance_cm"]
        u.log("HY05 reversed order and road invariance passed")


if __name__ == "__main__":
    run = RiverRun(json.loads((folder/"TM_12.json").read_text(encoding="utf-8")), "test")
    run.start_run()
