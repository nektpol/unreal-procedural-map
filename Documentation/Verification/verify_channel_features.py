"""Run in development PIE. Exercise features through grid sampling, water publication and road clearance."""
from pathlib import Path
import math
import json
import runpy
import unreal as u

folder = Path(__file__).parent
CarvingRun = runpy.run_path(str(folder/"verify_river_carving.py"))["CarvingRun"]


class FeaturesRun(CarvingRun):
    def test(self):
        yield from self.ready()
        manager=self.manager
        library=manager.hydrology_library
        temp=u.new_object(u.PWGHydrologyLibrary)
        temp.generation,temp.rivers,temp.lakes,temp.ocean=library.generation,library.rivers,library.lakes,library.ocean
        temp.drainage=u.new_object(u.PWGHydrologyDrainage)
        d=temp.drainage
        def grid_request():
            g,error=manager.request_connected_hydrology_grid(u.IntPoint(0,0))
            assert g,error
            return g
        try:
            manager.clear_hydrology_cache()
            manager.hydrology_library=temp
            g=grid_request()
            yield from self.wait_grid(g)
            n=g.get_river_network_summary().segment_count
            falls=rapids=joins=0
            steepest=(0,None)
            for i in range(n):
                if i%80==0: yield
                edge=g.read_river_segment(i)
                length,intervals=g.get_river_path_info(i)
                a=g.sample_river_section(i,0)
                b=g.sample_river_section(i,1)
                m=g.sample_river_section(i,(intervals//2)/intervals)
                grade=(a.water_level_cm-b.water_level_cm)/(100*length)
                assert abs(m.rapid_intensity-max(0,min(1,(grade-d.rapid_start_grade)/(d.rapid_full_grade-d.rapid_start_grade))))<1.e-4
                rapids+=int(m.rapid_intensity>0)
                falls+=int(m.waterfall_intensity==1)
                if grade>steepest[0]: steepest=(grade,i)
                if edge.upstream_count>1:
                    joins+=1
                    assert a.confluence_intensity==1
                if edge.downstream_index>=0:
                    nxt=g.sample_river_section(edge.downstream_index,0)
                    assert math.hypot(b.right_edge_cm.x-nxt.right_edge_cm.x,b.right_edge_cm.y-nxt.right_edge_cm.y)<.001
                    assert abs(b.water_level_cm-nxt.water_level_cm)<.001
            assert steepest[1] is not None and joins>0
            u.log(f"HY14 default profile: {n} links, {rapids} rapid links, {falls} falls, {joins} junctions")
            g.cancel_grid()
            d.waterfall_drop_meters=.01
            d.waterfall_minimum_grade=0
            g=grid_request()
            yield from self.wait_grid(g)
            i=steepest[1]
            length,intervals=g.get_river_path_info(i)
            lip=(intervals//2)/intervals
            toe=min(1.,lip+max(1,math.ceil(min(1,d.waterfall_face_meters/length)*intervals))/intervals)
            start=g.sample_river_section(i,0)
            end=g.sample_river_section(i,1)
            mid=g.sample_river_section(i,(lip+toe)/2)
            assert mid.waterfall_intensity==1
            assert abs(g.sample_river_section(i,toe).water_level_cm-end.water_level_cm)<.001
            assert mid.water_level_cm<start.water_level_cm+(end.water_level_cm-start.water_level_cm)*(lip+toe)/2
            manager.enable_hydrology=True
            manager.rebuild_river_carving()
            yield from self.published()
            # At section vertices the published top surface must include the fall.
            at=g.sample_river_section(i,lip)
            hit=manager.query_local_water(at.center_cm)
            assert hit and hit.has_water_surface and abs(hit.water_level_cm-at.water_level_cm)<.1
            roadz=at.water_level_cm+500
            spans,error=manager.analyze_road_water_crossings([u.Vector(at.left_edge_cm.x,at.left_edge_cm.y,roadz),
                                                              u.Vector(at.right_edge_cm.x,at.right_edge_cm.y,roadz)])
            assert not error and any(abs(s.minimum_clearance_cm-500)<.1 for s in spans)
            mesh,=manager.get_components_by_class(u.ProceduralMeshComponent)
            assert mesh.get_material(0).get_scalar_parameter_value("HydrologyFoamStrength")>0
            normals=u.ProceduralMeshLibrary.get_section_from_procedural_mesh(mesh,0)[2]
            assert any(n.z<.99 for n in normals), "River mesh needs slope-aware normals"
            level=mid.water_level_cm
            g.cancel_grid()
            manager.clear_hydrology_cache()
            g=grid_request()
            yield from self.wait_grid(g)
            assert g.sample_river_section(i,(lip+toe)/2).water_level_cm==level
            d.allow_waterfalls=False
            d.confluence_mix_meters=0
            flat=grid_request()
            yield from self.wait_grid(flat)
            m=flat.sample_river_section(i,.5)
            assert m.waterfall_intensity==0 and m.confluence_intensity==0
            assert abs(m.water_level_cm-(start.water_level_cm+end.water_level_cm)*.5)<.001
            u.log(f"HY14 verified waterfall geometry, road clearance, cold regeneration and disabling on link {i}")
        finally:
            manager.enable_hydrology=False
            manager.clear_river_carving()
            manager.hydrology_library=library
            manager.clear_hydrology_cache()


if __name__=="__main__":
    run=FeaturesRun(json.loads((folder/"TM_12.json").read_text()),"test")
    run.start_run()

