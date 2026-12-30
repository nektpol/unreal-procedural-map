"""Run in fresh development PIE. Settings are applied only to the PIE manager."""
import json
from pathlib import Path
import runpy
import time
import unreal as u

folder = Path(__file__).parent
base = runpy.run_path(str(folder/"test_modifier_streaming.py"))
get, put = base["get"], base["set_props"]
plan = json.loads((folder/"CO_04.json").read_text(encoding="utf-8"))


class Profile(base["Run"]):
    def snapshot(self, phase):
        u.log(f"CO04 snapshot {phase}")
        self.manager.call_method("PrintProfilingStatistics")
        self.manager.call_method("PrintMemoryStatistics")

    def drain(self, sample=False):
        start = time.perf_counter()
        i = 0
        while self.pending():
            if sample and i % plan["memory_stride"] == 0:
                self.manager.call_method("PrintMemoryStatistics")
            assert time.perf_counter()-start < self.cfg["timeout_seconds"]
            yield
            i += 1

    def profile(self):
        p = self.cfg["profile"]
        n = p["leg_frames"]
        frames = p["lead"]+2*n+p["tail"]
        self.half = .5*(self.params.map_chunk_size-1)*self.params.cell_size*self.params.global_scale
        params = self.params.copy()
        keys = set(plan["manager"]) | {"schedule_collision_replacements"}
        original = {k:get(self.manager,k) for k in keys}
        yield from self.ready()
        try:
            for index,name in enumerate(plan["passes"]):
                opts = plan["modes"][name].copy()
                scheduled = opts.pop("schedule_collision_replacements")
                put(self.manager, **plan["manager"], schedule_collision_replacements=scheduled,
                    chunk_generation_parameters=put(params.copy(), **opts))
                self.manager.generate_terrain_chunks()
                yield from self.ready()
                assert not self.reg.get_modifier_count()
                u.log(f"CO04 pass {index} {name} viewport={self.pc.get_viewport_size()}")
                self.snapshot("base")
                start = time.perf_counter()
                self.add(["channel"])
                yield from self.drain()
                u.log(f"CO04 initial_ms={(time.perf_counter()-start)*1000:.3f}")
                self.snapshot("channel")
                for offset in self.cfg["shifts_cm"]:
                    yield from self.publication(offset)
                self.snapshot("shifted")
                self.add(["road","foundation","clearing"])
                yield from self.ready()
                self.snapshot("mixed")
                for offset in self.cfg["road_raise_cm"]:
                    yield from self.publication(offset,"road")
                self.snapshot("graded")
                assert not self.pending() and self.chunk().get_collision_tile_count() == opts["collision_tiles_per_axis"]**2
                for y in range(-800,801,100):
                    self.compare(self.half,y,True)
                self.compare(*self.cfg["road_probe"],True)
                self.snapshot("travel")
                self.console(f"csvprofile frames={frames}")
                self.capturing = True
                for frame in range(frames):
                    f = frame-p["lead"]
                    if 0 <= f <= 2*n:
                        self.go(p["step_cm"]*min(f, 2*n-f))
                    yield
                self.capturing = False
                for _ in range(p["gap"]):
                    yield
                assert abs(self.pawn.get_actor_location().x)<1
                self.snapshot("return")
                yield from self.ready()
                self.compare(self.half,0,True)
                self.compare(*self.cfg["road_probe"],True)
                self.snapshot("settled")
                # Instrument a separate move, outside the timed passes.
                req = self.requests["channel"].copy()
                pts = list(req.points)
                for point in pts:
                    v = point.position
                    put(point,position=u.Vector(v.x,v.y+self.cfg["shifts_cm"][0],v.z))
                put(req,points=pts)
                u.log("CO04 memory")
                assert self.reg.update_modifier(req)
                yield from self.drain(True)
                self.compare(self.half,0,True)
                self.clear()
                yield from self.ready()
                assert not self.reg.get_modifier_count() and not get(self.manager,"deferred_collision_work")
                assert not self.grid()[1]
                self.snapshot("clean")
                u.log(f"CO04 done {index}")
        finally:
            self.go(0)
            self.clear()
            put(self.manager, **original, chunk_generation_parameters=params)
            self.manager.generate_terrain_chunks()


if __name__ == "__main__":
    run = Profile(json.loads((folder/plan["workload"]).read_text(encoding="utf-8")), "profile")
    run.start_run()
