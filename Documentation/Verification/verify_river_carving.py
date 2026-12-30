"""Run in fresh development PIE. No changes to the saved level or hydrology profiles."""
from pathlib import Path
import json
import runpy
import time
import unreal as u

folder = Path(__file__).parent
grid = runpy.run_path(str(folder/"verify_connected_grid.py"))


class CarvingRun(grid["ConnectedRun"]):
    def published(self):
        deadline = time.perf_counter()+self.cfg["timeout_seconds"]
        while self.manager.river_carving_pending:
            assert time.perf_counter()<deadline
            yield
        assert not self.manager.river_carving_error,self.manager.river_carving_error

    def test(self):
        yield from self.ready()
        m = self.manager
        prev = m.hydrology_library
        assert not m.enable_hydrology
        tol = self.cfg["height_tolerance_cm"]
        try:
            m.clear_hydrology_cache()
            g = self.request(0,False)
            yield from self.wait_grid(g)
            n = g.get_river_network_summary().segment_count
            assert n>0
            m.enable_hydrology=True
            m.carving_center_region=u.IntPoint(0,0)
            m.rebuild_river_carving()
            yield from self.published()
            assert m.get_river_carving_count()==self.reg.get_modifier_count()==n
            assert not self.reg.capture_modifier_state().modifiers
            found = []
            maxcut = prev.drainage.maximum_carve_meters*100
            for i in range(n):
                if i%50==0:
                    yield
                s = g.sample_river_section(i,.5)
                p = s.center_cm
                # Development terrain has whole-meter grid nodes.
                xy = u.Vector2D(round(p.x/100)*100,round(p.y/100)*100)
                original = m.try_evaluate_original_surface_data(xy).height
                carved = m.try_evaluate_procedural_surface_data(xy).height
                cut = original-carved
                assert -.01<=cut<=maxcut+.01,(i,cut)
                if cut>100. and s.width_meters>=4:
                    found.append((xy.x**2+xy.y**2,i,xy,original,carved))
            assert found
            _,idx,xy,original,carved = min(found,key=lambda r:r[0])
            ids = sorted(k.export_text() for k in self.reg.get_modifiers_at_point(xy))
            assert ids
            u.log(f"HY09 count={n} cut_probes={len(found)} segment={idx} xy={xy} natural={original} carved={carved}")
            m.clear_river_carving()
            # TM12's expected visible grid count assumes a chunk-centered camera.
            center = m.get_chunk_world_location(m.get_chunk_coordinate(u.Vector(xy.x,xy.y,0)))
            self.pawn.set_actor_location(u.Vector(center.x,center.y,self.start.z),False,True)
            yield from self.ready()
            # Unmodified collision can use a coarser LOD than the height query.
            baseline_hit = self.trace(xy.x,xy.y)
            assert abs(self.loaded(xy.x,xy.y)-original)<tol
            m.rebuild_river_carving()
            yield from self.published()
            yield from self.ready()
            def check(z):
                actual = self.loaded(xy.x,xy.y)
                hit = self.trace(xy.x,xy.y)
                expected_hit = baseline_hit if z==original else z
                assert abs(actual-z)<tol and abs(hit-expected_hit)<tol,(z,actual,expected_hit,hit)
                return hit
            hit = check(carved)
            assert abs(hit-baseline_hit)>tol
            u.log(f"HY09 original collision Z={baseline_hit:.3f}, carved collision Z={hit:.3f}")
            before = self.reg.get_modifier_revision()
            m.clear_hydrology_cache()
            m.rebuild_river_carving()
            yield from self.published()
            assert self.reg.get_modifier_revision()==before+1
            yield from self.ready()
            assert sorted(k.export_text() for k in self.reg.get_modifiers_at_point(xy))==ids
            check(carved)
            # A rejected replacement must not remove the last good provider.
            tmp = u.new_object(u.PWGHydrologyLibrary)
            tmp.generation,tmp.rivers,tmp.lakes = prev.generation,prev.rivers,prev.lakes
            tmp.drainage = u.new_object(u.PWGHydrologyDrainage)
            tmp.drainage.max_carving_segments=1
            m.hydrology_library=tmp
            m.rebuild_river_carving()
            deadline = time.perf_counter()+self.cfg["timeout_seconds"]
            while m.river_carving_pending:
                assert time.perf_counter()<deadline
                yield
            assert "budget" in m.river_carving_error,m.river_carving_error
            assert self.reg.get_modifier_revision()==before+1
            m.hydrology_library=prev
            check(carved)
            m.clear_river_carving()
            yield from self.ready()
            check(original)
            assert self.reg.get_modifier_count()==0
            m.generate_terrain_chunks()
            yield from self.published()
            yield from self.ready()
            check(carved)
            assert m.get_river_carving_count()==n
            m.clear_river_carving()
            yield from self.ready()
            check(original)
            u.log(f"HY09 loaded, collision, atomic failure, regeneration and removal passed. Collision Z={hit:.3f}")
        finally:
            m.hydrology_library=prev
            m.enable_hydrology=False
            m.clear_river_carving()
            m.clear_hydrology_cache()
            self.pawn.set_actor_location(self.start,False,True)
        yield from self.ready()


if __name__ == "__main__":
    run = CarvingRun(json.loads((folder/"TM_12.json").read_text(encoding="utf-8")), "test")
    run.start_run()
