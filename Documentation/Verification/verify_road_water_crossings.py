"""Run in development PIE. Exercise the Blueprint hydrology and proposed road APIs."""
from pathlib import Path
import math
import json
import runpy
import time
import unreal as u

folder = Path(__file__).parent
CarvingRun = runpy.run_path(str(folder/"verify_river_carving.py"))["CarvingRun"]


class CrossingRun(CarvingRun):
    def test(self):
        yield from self.ready()
        m = self.manager
        library = m.hydrology_library
        m.clear_hydrology_cache()
        grid = self.request(0,False)
        yield from self.wait_grid(grid)
        def analyze(points):
            spans,error = m.analyze_road_water_crossings(points)
            assert not error,error
            return list(spans)
        def point(xy,z):
            return u.Vector(xy.x,xy.y,z)
        def signature(spans):
            return [(str(c.water_id),c.start_distance_cm,c.end_distance_cm,c.minimum_clearance_cm,c.meets_clearance) for c in spans]
        try:
            assert m.query_local_water(u.Vector2D(0,0)) is None
            m.enable_hydrology = True
            m.rebuild_river_carving()
            yield from self.published()
            # Choose an interior, unambiguous channel away from joins and lakes.
            for i in range(grid.get_river_network_summary().segment_count):
                length,intervals=grid.get_river_path_info(i)
                if intervals<2: continue
                t=round(intervals*.5)/intervals
                s=grid.sample_river_section(i,t)
                w=m.query_local_water(s.center_cm)
                if w and w.has_water_surface and str(w.water_id)==str(s.river_id) and abs(w.water_level_cm-s.water_level_cm)<.05:
                    axis=s.right*(s.width_meters*100)
                    a,b=s.center_cm-axis,s.center_cm+axis
                    wa,wb=m.query_local_water(a),m.query_local_water(b)
                    if wa and wb and not wa.has_water_surface and not wb.has_water_surface:
                        break
            else:
                raise AssertionError("No isolated channel")
            assert abs(w.terrain_height_cm-m.try_evaluate_procedural_surface_data(s.center_cm).height)<.01
            assert abs(w.depth_cm-max(0,w.water_level_cm-w.terrain_height_cm))<.01
            assert math.hypot(w.velocity_meters_per_second.x-s.tangent.x*s.speed_meters_per_second,w.velocity_meters_per_second.y-s.tangent.y*s.speed_meters_per_second)<.02
            road=[point(a,s.water_level_cm+10000),point(s.center_cm,s.water_level_cm+10000),point(b,s.water_level_cm+10000)]
            spans=analyze(road)
            assert len(spans)==1 and spans[0].meets_clearance,(i,s.width_meters,signature(spans))
            assert len(analyze([road[0],road[2]]))==1
            assert not analyze([road[0],point(a+s.right*.01,road[0].z)])
            c=spans[0]
            assert abs(c.end_distance_cm-c.start_distance_cm-100*s.width_meters)<.5
            assert abs(c.minimum_clearance_cm-10000)<1
            reverse=analyze(list(reversed(road)))[0]
            assert math.hypot(c.road_entry_cm.x-reverse.road_exit_cm.x,c.road_entry_cm.y-reverse.road_exit_cm.y,c.road_entry_cm.z-reverse.road_exit_cm.z)<.01
            road[1]=point(s.center_cm,s.water_level_cm-100)
            low=analyze(road)[0]
            assert abs(low.minimum_clearance_cm+100)<.1 and not low.meets_clearance
            assert abs(c.required_clearance_cm-max(100*library.drainage.road_freeboard_meters,w.flood_margin_cm))<.01
            assert m.query_local_water(u.Vector2D(1.e12,0)) is None
            assert m.analyze_road_water_crossings([road[0],road[0]]) is None
            assert m.analyze_road_water_crossings([road[0],u.Vector(1.e12,0,0)]) is None
            basin_count,_,_=grid.get_basin_summary()
            lake_found=False
            for j in range(basin_count):
                basin=grid.read_basin(j)
                if str(basin.lake_id)=="None": continue
                xy=grid.read_grid_node(basin.deepest_cell.x,basin.deepest_cell.y)[0]
                lake=m.query_local_water(xy)
                if lake and str(lake.water_id)==str(basin.lake_id):
                    assert abs(lake.water_level_cm-grid.sea_level_cm-100*basin.spill_elevation_meters)<.05
                    assert lake.velocity_meters_per_second==u.Vector2D(0,0)
                    lake_found=True
                    break
            assert lake_found
            ocean_id=str(library.ocean.water_id)
            seen_coast=False
            for y in range(0,grid.cells_per_region,4):
                for x in range(0,grid.cells_per_region,4):
                    if not grid.read_basin_cell(x,y).sea_connected: continue
                    xy=grid.read_grid_node(x,y)[0]
                    sea=m.query_local_water(xy)
                    if sea and str(sea.water_id)==ocean_id:
                        assert abs(sea.water_level_cm-grid.sea_level_cm)<.01
                        seen_coast=True
                        break
                if seen_coast: break
            assert seen_coast
            saved=signature(analyze(road))
            temp=u.new_object(u.PWGHydrologyLibrary)
            temp.generation,temp.rivers,temp.lakes,temp.ocean=library.generation,library.rivers,library.lakes,library.ocean
            temp.drainage=u.new_object(u.PWGHydrologyDrainage)
            temp.drainage.generate_water_geometry=False
            temp.drainage.max_water_query_patches=1
            m.hydrology_library=temp
            m.rebuild_river_carving()
            deadline=time.perf_counter()+self.cfg["timeout_seconds"]
            while m.river_carving_pending:
                assert time.perf_counter()<deadline
                yield
            assert "budget" in m.river_carving_error and signature(analyze(road))==saved
            temp.drainage.max_water_query_patches=library.drainage.max_water_query_patches
            m.rebuild_river_carving()
            yield from self.published()
            assert signature(analyze(road))==saved
            temp.drainage.max_road_query_points=2
            temp.drainage.max_road_query_candidates=1
            m.rebuild_river_carving()
            yield from self.published()
            assert m.analyze_road_water_crossings(road) is None
            assert m.analyze_road_water_crossings([road[0],road[2]]) is None
            m.clear_river_carving()
            assert m.query_local_water(s.center_cm) is None
            u.log(f"HY13 passed river/lake/coast and dry queries, segment {i}, crossing {c.end_distance_cm-c.start_distance_cm:.2f} cm, low clearance {low.minimum_clearance_cm:.2f} cm, reversal, budgets, mesh-off rebuild and clearing")
        finally:
            m.hydrology_library=library
            m.enable_hydrology=False
            m.clear_river_carving()

if __name__=="__main__":
    run=CrossingRun(json.loads((folder/"TM_12.json").read_text()),"test")
    run.start_run()


