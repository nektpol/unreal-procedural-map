"""Run in development PIE. Reports and raw UE CSV captures go under Saved/Profiling."""
from pathlib import Path
import json
import runpy
import time
import unreal as u

folder=Path(__file__).parent
CarvingRun=runpy.run_path(str(folder/"verify_river_carving.py"))["CarvingRun"]
profile=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))/"Profiling"
config=json.loads((folder/"HY_16.json").read_text())


config.update(globals().get("capture_overrides", {}))


class StreamRun(CarvingRun):
    def move(self,x,y):
        self.pawn.set_actor_location(u.Vector(x,y,self.start.z),False,True)

    def publish(self, enabled, cold=False):
        if cold:
            self.manager.clear_hydrology_cache()
        settings=self.manager.capture_hydrology_state().settings
        settings.enable_hydrology=enabled
        t=time.perf_counter()
        assert self.manager.apply_hydrology_runtime_settings(settings,True),self.manager.river_carving_error
        submit=time.perf_counter()-t
        gaps=[]
        while self.manager.river_carving_pending:
            assert time.perf_counter()-t<self.cfg["timeout_seconds"]
            previous=time.perf_counter()
            yield
            gaps.append((time.perf_counter()-previous)*1000)
        assert not self.manager.river_carving_error,self.manager.river_carving_error
        self.report["publication"].append(dict(enabled=enabled,cold=cold,submit_ms=1000*submit,
            elapsed_ms=1000*(time.perf_counter()-t),max_tick_gap_ms=max(gaps,default=0)))
        yield from self.ready()

    def signature(self):
        m=self.manager
        section=self.section
        xy=section.center_cm
        z=section.water_level_cm+500
        road=[u.Vector(v.x,v.y,z) for v in (section.left_edge_cm,section.right_edge_cm)]
        spans,error=m.analyze_road_water_crossings(road)
        assert spans and not error
        hit=m.query_local_water(xy)
        assert hit and hit.has_water_surface
        return [str(hit.water_id),hit.water_level_cm,hit.depth_cm,self.reg.sample_environment_mask(xy).wetness,
            self.reg.is_foliage_suppressed(xy,self.params.grass_definition),
            [(str(s.water_id),s.start_distance_cm,s.end_distance_cm,s.minimum_clearance_cm,s.meets_clearance) for s in spans]]

    def profile_publication(self):
        yield from self.ready()
        self.add(["road"])
        run=json.loads((profile/"HY16_run.json").read_text())
        self.move(*run["capture_origin_cm"])
        yield from self.ready()
        settings=self.manager.capture_hydrology_state().settings
        settings.enable_hydrology=True
        results=[]
        centers = globals().get("publication_centers", config["publication_centers_x"])
        for index, center in enumerate(centers):
            cold = index == 0
            settings.center_region = u.IntPoint(center, 0)
            if cold: self.manager.clear_hydrology_cache()
            before=set((profile/"CSV").glob("*.csv"))
            frames=config["publication_capture_frames"]
            self.console(f"csvprofile frames={frames}")
            self.capturing=True
            for _ in range(config["publication_lead_frames"]): yield
            t=time.perf_counter()
            assert self.manager.apply_hydrology_runtime_settings(settings,True)
            yield from self.published()
            elapsed=(time.perf_counter()-t)*1000
            for _ in range(frames+config["capture_gap_frames"]): yield
            self.capturing=False
            new=set((profile/"CSV").glob("*.csv"))-before
            assert len(new)==1
            results.append(dict(center=center,cold=cold,file=new.pop().name,elapsed_ms=elapsed))
            yield from self.ready()
        settings.enable_hydrology=False
        assert self.manager.apply_hydrology_runtime_settings(settings)
        (profile/"HY16_publication.json").write_text(json.dumps(results,indent=2))
        u.log("HY16 recorded publications near the crossing")

    def window_switch(self):
        yield from self.ready()
        self.add(["road"])
        settings=self.manager.capture_hydrology_state().settings
        cfg=self.manager.hydrology_library.generation
        stride=100*cfg.sample_spacing_meters*cfg.cells_per_region
        assert cfg.prefetch_rings>=1
        left=u.Vector2D((-cfg.prefetch_rings+.5)*stride,0)
        right=u.Vector2D((cfg.prefetch_rings+1.5)*stride,0)
        signatures=[]
        for x in (0,1,0):
            settings.enable_hydrology=True
            settings.center_region=u.IntPoint(x,0)
            assert self.manager.apply_hydrology_runtime_settings(settings,True)
            yield from self.published()
            signatures.append(self.manager.capture_hydrology_state().grid_signature)
            assert (self.manager.query_local_water(left) is not None)==(x==0)
            assert (self.manager.query_local_water(right) is not None)==(x==1)
            assert self.reg.get_modifier(self.requests["road"].modifier_id)
        assert signatures[0]==signatures[-1] and signatures[0]!=signatures[1]
        settings.enable_hydrology=False
        assert self.manager.apply_hydrology_runtime_settings(settings)
        assert self.manager.query_local_water(left) is None
        u.log("HY16 verified explicit planning window round trip, query coverage and persistent road")

    def test(self):
        m=self.manager
        self.report={"publication":[],"travel":[],"captures":[],"viewport":list(self.pc.get_viewport_size())}
        yield from self.ready()
        self.add(["road"])
        yield from self.publish(True,True)
        g,msg=m.request_connected_hydrology_grid(u.IntPoint(0,0))
        assert g and g.cache_hit,msg
        yield from self.wait_grid(g)
        n=g.get_river_network_summary().segment_count
        probes=[]
        seams=0
        for i in range(n):
            if i%80==0: yield
            e=g.read_river_segment(i)
            if e.downstream_index>=0 and g.grid_to_region_cell(e.from_cell)[0]!=g.grid_to_region_cell(e.to_cell)[0]:
                a=g.sample_river_section(i,1)
                b=g.sample_river_section(e.downstream_index,0)
                assert a.center_cm==b.center_cm and abs(a.water_level_cm-b.water_level_cm)<.001
                seams+=1
            s=g.sample_river_section(i,.5)
            xy=u.Vector2D(round(s.center_cm.x/100)*100,round(s.center_cm.y/100)*100)
            surface=m.try_evaluate_procedural_surface_data(xy)
            if not surface: continue
            cut=m.try_evaluate_original_surface_data(xy).height-surface.height
            if cut>config["minimum_cut_cm"] and s.width_meters>=config["minimum_probe_width_m"]:
                probes.append((xy.x**2+xy.y**2,i,xy))
        assert seams and probes
        _,idx,xy=min(probes,key=lambda item:item[0])
        self.section=g.sample_river_section(idx,.5)
        reference=self.signature()
        home=m.get_chunk_coordinate(u.Vector(xy.x,xy.y,0))
        center=m.get_chunk_world_location(home)
        size=self.params.cell_size*(self.params.map_chunk_size-1)*self.params.global_scale
        self.report.update(links=n,seams=seams,probe_link=idx,region_stride_cm=g.region_stride*g.spacing_cm)
        g.cancel_grid()
        signature=m.capture_hydrology_state().grid_signature
        revision=self.reg.get_modifier_revision()
        seen_lods=set()
        for offset in config["chunk_offsets"]:
            self.move(center.x+size*offset,center.y)
            yield from self.ready()
            c=m.get_chunk_at_coordinate(home)
            visible=bool(c and c.terrain_mesh.is_visible() and c.terrain_mesh.get_num_sections())
            lod=c.get_current_lod() if visible else -1
            seen_lods.add(lod)
            assert self.signature()==reference and self.reg.get_modifier_revision()==revision
            assert m.capture_hydrology_state().grid_signature==signature
            region=m.locate_hydrology_region(u.Vector2D(center.x+size*offset,center.y))
            self.report["travel"].append(dict(offset=offset,lod=lod,region=[region.x,region.y]))
            if offset==0:
                ground=m.try_evaluate_procedural_surface_data(xy).height
                assert abs(self.trace(xy.x,xy.y)-ground)<self.cfg["height_tolerance_cm"]
                assert abs(self.loaded(xy.x,xy.y)-ground)<self.cfg["height_tolerance_cm"]
        assert -1 in seen_lods and len(seen_lods)>=3,seen_lods
        self.move(0,0)
        yield from self.ready()
        yield from self.publish(True,True)
        assert self.signature()==reference
        self.report["query_batch_count"]=config["query_repetitions"]
        t=time.perf_counter()
        for _ in range(config["query_repetitions"]):
            assert self.signature()==reference
        self.report["query_batch_ms"]=1000*(time.perf_counter()-t)
        start=center if config["capture_near_river"] else self.start
        self.move(start.x,start.y)
        yield from self.ready()
        self.report["capture_origin_cm"]=[start.x,start.y]
        frames=config["lead_frames"]+2*config["leg_frames"]+config["tail_frames"]
        for stage in config["passes"]:
            yield from self.publish(stage=="on")
            assert m.get_river_carving_count()==(n if stage=="on" else 0)
            assert self.reg.get_modifier_count()==1+m.get_river_carving_count()
            before=set((profile/"CSV").glob("*.csv"))
            self.console(f"csvprofile frames={frames}")
            self.capturing=True
            for tick in range(frames):
                f=tick-config["lead_frames"]
                if 0<=f<=2*config["leg_frames"]:
                    self.move(start.x+config["step_cm"]*min(f,2*config["leg_frames"]-f),start.y)
                yield
            self.capturing=False
            for _ in range(config["capture_gap_frames"]): yield
            new=set((profile/"CSV").glob("*.csv"))-before
            assert len(new)==1,new
            self.report["captures"].append([stage,new.pop().name])
            u.log(f"HY16 finished capture {stage}")
        (profile/"HY16_run.json").write_text(json.dumps(self.report,indent=2))
        u.log(f"HY16 passed {n} links, {seams} seams, LODs {sorted(seen_lods)} and four captures")


run=StreamRun(json.loads((folder/"TM_12.json").read_text()),globals().get("mode","test"))
run.start_run()
