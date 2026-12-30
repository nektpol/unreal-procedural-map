"""Run in fresh development PIE. Reuses TM 12's configured road and tolerances."""
from pathlib import Path
import json
import runpy
import time
import unreal as u

folder = Path(__file__).parent
base = runpy.run_path(str(folder/"test_modifier_streaming.py"))


def values(s):
    return s.altitude_meters, s.temperature, s.precipitation, s.moisture


class RegionRun(base["Run"]):
    def fetch(self, x, y):
        g, error = self.manager.request_hydrology_grid(u.IntPoint(x,y))
        assert g, error
        deadline = time.perf_counter()+self.cfg["timeout_seconds"]
        while g.get_grid_state() == u.PWGGridState.PENDING:
            assert time.perf_counter() < deadline
            yield
        assert g.get_grid_state() == u.PWGGridState.READY
        return g

    def test(self):
        yield from self.ready()
        m = self.manager
        count = lambda: len(u.GameplayStatics.get_all_actors_of_class(self.world,u.PWGTerrainChunk))
        before = count()
        a = yield from self.fetch(-1,-1)
        n = a.cells_per_region
        for dx,dy in [(1,0),(0,1)]:
            b = yield from self.fetch(dx-1,dy-1)
            for i in range(n+1):
                p,s = a.read_grid_node(n if dx else i, n if dy else i)
                q,t = b.read_grid_node(0 if dx else i, 0 if dy else i)
                assert p == q and values(s) == values(t)
                assert values(s) == values(m.sample_natural_hydrology(p))
            b.cancel_grid()
        assert a.read_grid_node(-1,0) is None and a.sample_grid(u.Vector2D(1,1)) is None
        p,s = a.read_grid_node(0,0)
        assert m.locate_hydrology_region(p) == u.IntPoint(-1,-1)
        center = p + u.Vector2D(a.spacing_cm/2,a.spacing_cm/2)
        corners = [values(a.read_grid_node(x,y)[1]) for x in range(2) for y in range(2)]
        for actual,group in zip(values(a.sample_grid(center)),zip(*corners)):
            assert abs(actual-sum(group)/4) < .001
        remote = yield from self.fetch(6,-4)
        xy,h = remote.read_grid_node(n//2,n//2)
        assert m.try_get_terrain_surface_data(xy) is None
        ref = m.try_get_environment_data(xy,u.PWGEnvironmentQueryMode.PROCEDURAL_ONLY)
        assert abs(h.altitude_meters-ref.altitude_metres) < .001
        assert max(abs(x-y) for x,y in zip(values(h)[1:],(ref.temperature,ref.precipitation,ref.moisture))) < .0001
        assert before == count()
        remote.cancel_grid()
        cancelled,err = m.request_hydrology_grid(u.IntPoint(3,3))
        assert cancelled,err
        cancelled.cancel_grid()
        assert cancelled.get_grid_state()==u.PWGGridState.CANCELLED
        probe = u.Vector2D(*self.cfg["road_probe"])
        natural = values(m.sample_natural_hydrology(probe))
        self.add(["road"])
        yield from self.ready()
        delta = abs(self.loaded(probe.x,probe.y)-(natural[0]*100+a.sea_level_cm))
        assert delta > self.cfg["height_tolerance_cm"], delta
        assert values(m.sample_natural_hydrology(probe)) == natural
        again = yield from self.fetch(-1,-1)
        for y in range(n+1):
            if y % 8 == 0:
                yield
            for x in range(n+1):
                assert values(a.read_grid_node(x,y)[1]) == values(again.read_grid_node(x,y)[1])
        a.cancel_grid()
        again.cancel_grid()
        self.clear()
        yield from self.ready()
        assert abs(self.loaded(probe.x,probe.y)-(natural[0]*100+self.params.water_level)) < self.cfg["height_tolerance_cm"]
        u.log(f"HY02 seams={2*(n+1)} repeat={(n+1)**2} chunks={before} road_delta_cm={delta:.3f}")


if __name__ == "__main__":
    run = RegionRun(json.loads((folder/"TM_12.json").read_text(encoding="utf-8")), "test")
    run.start_run()
