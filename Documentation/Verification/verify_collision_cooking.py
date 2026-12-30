"""Run in fresh development PIE. Reuses TM 12's configured channel, route and tolerances."""
from pathlib import Path
import json
import runpy
import time

import unreal as u

folder = Path(__file__).parent
base = runpy.run_path(str(folder/"test_modifier_streaming.py"))
get = base["get"]
set_props = base["set_props"]


class CookRun(base["Run"]):
    def tick(self, dt):
        if self.world and self.manager and self.pawn:
            active = sum(c.is_collision_cooking() for c in self.watched if c)
            self.peak = max(self.peak, active)
        super().tick(dt)

    def test(self):
        self.half = .5*(self.params.map_chunk_size-1)*self.params.cell_size*self.params.global_scale
        budget = get(self.manager, "max_concurrent_collision_tasks")
        async_mode = self.params.async_collision_cooking
        yield from self.ready()
        self.watched = [self.chunk(i) for i in range(-1, 3)]
        self.add(["channel"])
        yield from self.ready()
        assert self.peak <= budget
        assert async_mode or not self.peak
        if async_mode:
            original = self.requests["channel"]
            moved = original.copy()
            points = list(moved.points)
            for point in points:
                v = point.position
                set_props(point, position=u.Vector(v.x,v.y+self.cfg["shifts_cm"][0],v.z))
            set_props(moved, points=points)
            assert self.reg.update_modifier(moved)
            deadline = time.perf_counter()+self.cfg["timeout_seconds"]
            while not any(c.is_collision_cooking() for c in self.watched):
                assert self.pending() and time.perf_counter()<deadline, "No live cook observed"
                yield
            assert self.reg.update_modifier(original)
            assert not any(c.is_collision_cooking() for c in self.watched)
            yield from self.ready()
            assert self.peak <= budget
            for y in range(-800,801,100):
                self.compare(self.half,y,True)
            u.log("CO01 superseded active cook and verified replacement")
        self.manager.call_method("PrintProfilingStatistics")
        for offset in self.cfg["shifts_cm"]:
            yield from self.publication(offset)
        self.manager.call_method("PrintProfilingStatistics")
        assert self.peak <= budget
        assert bool(self.peak)==async_mode
        self.clear()
        yield from self.ready()
        u.log(f"CO01 async={async_mode} peak observed={self.peak} limit={budget}")


if __name__ == "__main__":
    run = CookRun(json.loads((folder/"TM_12.json").read_text(encoding="utf-8")), "test")
    run.watched = []
    run.peak = 0
    run.start_run()
