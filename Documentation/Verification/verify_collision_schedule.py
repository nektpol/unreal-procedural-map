"""Run during fresh development PIE on DevelopProceduralWorld, async collision enabled."""
import json
from pathlib import Path
import runpy
import time
import unreal as u

folder = Path(__file__).parent
base = runpy.run_path(str(folder/"test_modifier_streaming.py"))
get, put = base["get"], base["set_props"]


class ScheduleRun(base["Run"]):
    def sample(self):
        starts, publishes, deferred = [get(self.manager, k) for k in (
            "collision_tile_starts_this_frame", "collision_publications_this_frame", "deferred_collision_work")]
        assert starts <= 1 and publishes <= 1, (starts, publishes)
        self.starts += starts
        self.publishes += publishes
        self.peak = max(self.peak, deferred)
        return deferred

    def wait_for_queue(self):
        deadline = time.perf_counter()+self.cfg["timeout_seconds"]
        while True:
            yield
            if self.sample():
                return
            assert time.perf_counter() < deadline and self.pending(), "No deferred work seen"

    def test(self):
        self.half = .5*(self.params.map_chunk_size-1)*self.params.cell_size*self.params.global_scale
        assert self.params.async_collision_cooking and self.params.collision_tiles_per_axis > 1
        assert get(self.manager, "max_concurrent_collision_tasks") > 1
        self.peak = self.starts = self.publishes = 0
        config = dict(schedule_collision_replacements=True, max_collision_tile_starts_per_frame=1,
                      max_collision_publications_per_frame=1, collision_scheduling_budget_ms=0.,
                      collision_promotion_frames=2)
        original = {k:get(self.manager,k) for k in config}
        yield from self.ready()
        try:
            put(self.manager, **config)
            self.add(["channel"])
            yield from self.wait_for_queue()
            # Cancel after a start is queued, while the published surface is still the base.
            self.clear()
            yield from self.ready()
            assert self.sample() == 0 and not self.reg.get_modifier_count()
            self.add(["channel"])
            yield from self.wait_for_queue()
            put(self.manager, schedule_collision_replacements=False)
            yield from self.ready()
            assert not get(self.manager,"deferred_collision_work")
            self.compare(self.half,0,True)
            put(self.manager, **config)
            self.manager.generate_terrain_chunks()
            deadline = time.perf_counter()+self.cfg["timeout_seconds"]
            while True:
                yield
                deferred = self.sample()
                assert time.perf_counter() < deadline, "Regeneration stalled"
                if not deferred and all(self.manager.is_chunk_ready(u.IntPoint(i,0),u.TerrainReadinessType.COLLISION)
                                        for i in [0,1]):
                    break
            self.compare(self.half,0,True)
            assert self.starts and self.publishes and self.peak
            yield from self.ready()
            for offset in self.cfg["shifts_cm"]:
                yield from self.publication(offset)
                self.compare(self.half,0,True)
            self.clear()
            yield from self.ready()
            assert self.sample() == 0
            u.log(f"CO03 capped samples starts={self.starts} publications={self.publishes} peak_deferred={self.peak}")
        finally:
            put(self.manager, **original)


if __name__ == "__main__":
    run = ScheduleRun(json.loads((folder/"TM_12.json").read_text(encoding="utf-8")), "test")
    run.start_run()
