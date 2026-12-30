"""Run in fresh development PIE on DevelopProceduralWorld with TM 12 settings."""
from pathlib import Path
import json
import runpy
import time

import unreal as u

folder = Path(__file__).parent
base = runpy.run_path(str(folder/"test_modifier_streaming.py"))


class TileRun(base["Run"]):
    def active(self):
        return {m.get_path_name() for m in self.chunk().get_components_by_class(u.ProceduralMeshComponent)
                if m.get_collision_enabled() == u.CollisionEnabled.QUERY_AND_PHYSICS}

    def probes(self):
        # At sample spacing so the procedural height is an exact triangle vertex.
        cell = self.params.cell_size*self.params.global_scale
        n = self.params.map_chunk_size-1
        for i in range(1, self.axis):
            edge = round(i*n/self.axis)
            for k in range(1, n):
                x, y = edge*cell-self.half, k*cell-self.half
                self.compare(x,y,True)
                self.compare(y,x,True)

    def publication(self, offset, role="channel"):
        before = self.active()
        yield from super().publication(offset, role)
        after = self.active()
        count = self.chunk().get_collision_tile_count()
        cooked = self.chunk().get_last_collision_tiles_cooked()
        assert len(after) == count == self.axis**2, (count, after)
        assert len(after-before) == cooked, (after,before,cooked)
        if role == "road" and self.axis > 1:
            assert 0 < cooked < count, (cooked,count)
        u.log(f"CO02 {role} origin cooked={cooked}/{count} retained={len(after & before)}")

    def test(self):
        self.axis = self.params.collision_tiles_per_axis
        self.half = .5*(self.params.map_chunk_size-1)*self.params.cell_size*self.params.global_scale
        yield from self.ready()
        original = self.chunk().get_collision_tile_count()
        start = time.perf_counter()
        self.add(["channel"])
        while self.pending():
            assert time.perf_counter()-start < self.cfg["timeout_seconds"]
            yield
        u.log(f"CO02 axis={self.axis} initial_ms={(time.perf_counter()-start)*1000:.2f} original={original}")
        self.probes()
        for offset in self.cfg["shifts_cm"]:
            yield from self.publication(offset)
        self.add(["road"])
        yield from self.ready()
        for offset in self.cfg["road_raise_cm"]:
            yield from self.publication(offset,"road")
        self.probes()
        self.clear()
        yield from self.ready()
        assert self.chunk().get_collision_tile_count() == len(self.active()) == original
        u.log(f"CO02 restored axis={self.axis} bodies={original}")


if __name__ == "__main__":
    run = TileRun(json.loads((folder/"TM_12.json").read_text(encoding="utf-8")), "test")
    run.start_run()
