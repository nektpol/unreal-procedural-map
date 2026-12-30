"""Run prepare then reload in separate development PIE worlds with the same unique slot prefix."""
from pathlib import Path
import json
import runpy
import time
import unreal as u

folder = Path(__file__).parent
CarvingRun = runpy.run_path(str(folder/"verify_river_carving.py"))["CarvingRun"]
slots = [slot_prefix+"_"+name for name in ("water","roads")]


class PersistenceRun(CarvingRun):
    def store(self, cls, state, slot):
        assert not u.GameplayStatics.does_save_game_exist(slot,0)
        obj = u.GameplayStatics.create_save_game_object(cls)
        obj.state = state
        assert u.GameplayStatics.save_game_to_slot(obj,slot,0)

    def prepare(self):
        yield from self.ready()
        m=self.manager
        self.add(["road"])
        roads=self.reg.capture_modifier_state()
        assert len(roads.modifiers)==1
        self.store(u.PWGModifierSaveGame,roads,slots[1])
        cfg=m.capture_hydrology_state().settings
        cfg.enable_hydrology=True
        assert m.apply_hydrology_runtime_settings(cfg,True)
        yield from self.published()
        g,msg=m.request_connected_hydrology_grid(cfg.center_region)
        assert g,msg
        yield from self.wait_grid(g)
        n=m.get_river_carving_count()
        for i in range(n):
            guid=g.get_river_link_id(i)
            xy=g.sample_river_section(i,.5).center_cm
            plan=g.read_river_segment(i).from_cell
            cell=g.read_basin_cell(plan.x,plan.y)
            hit=m.query_local_water(xy)
            if cell.basin_index<0 and not cell.sea_connected and len(self.reg.get_modifiers_at_point(xy))==1 and hit and str(hit.kind).find("RIVER")>=0:
                break
        else: raise AssertionError("Missing channel probe")
        cfg.excluded_river_links=[guid]
        assert m.apply_hydrology_runtime_settings(cfg,True)
        assert not m.capture_hydrology_state().settings.excluded_river_links
        yield from self.published()
        state=m.capture_hydrology_state()
        assert state.published and m.get_river_carving_count()==n-1
        assert self.reg.get_modifier(guid) is None
        assert self.reg.get_modifier(roads.modifiers[0].request.modifier_id)
        self.store(u.PWGHydrologySaveGame,state,slots[0])
        assert len(self.reg.capture_modifier_state().modifiers)==1
        wet=m.query_local_water(xy)
        assert wet and not wet.has_water_surface
        u.log(f"HY15 prepared disk saves with {n-1} active links and one authored road; excluded location has water={wet.has_water_surface}")

    def reload(self):
        yield from self.ready()
        m=self.manager
        state=u.GameplayStatics.load_game_from_slot(slots[0],0).state
        roads=u.GameplayStatics.load_game_from_slot(slots[1],0).state
        assert not m.capture_hydrology_state().published
        assert self.reg.restore_modifier_state(roads).success
        assert m.restore_hydrology_state(state,True)
        yield from self.published()
        actual=m.capture_hydrology_state()
        assert actual.grid_signature==state.grid_signature and actual.settings.excluded_river_links==state.settings.excluded_river_links
        g,msg=m.request_connected_hydrology_grid(state.settings.center_region)
        assert g,msg
        yield from self.wait_grid(g)
        guid=state.settings.excluded_river_links[0]
        n=g.get_river_network_summary().segment_count
        i=next(i for i in range(n) if g.get_river_link_id(i)==guid)
        section=g.sample_river_section(i,.5)
        xy=section.center_cm
        assert m.get_river_carving_count()==n-1 and self.reg.get_modifier(guid) is None
        assert self.reg.get_modifier(roads.modifiers[0].request.modifier_id)
        # Missing or incompatible saves cannot overwrite a committed world.
        bad=state.copy()
        bad.world_seed+=1
        assert not m.restore_hydrology_state(bad) and m.get_river_carving_count()==n-1
        bad=state.copy()
        bad.grid_signature ^= 1
        assert m.restore_hydrology_state(bad,True)
        deadline=time.perf_counter()+self.cfg["timeout_seconds"]
        while m.river_carving_pending:
            assert time.perf_counter()<deadline
            yield
        assert "grid" in m.river_carving_error and m.capture_hydrology_state().grid_signature==state.grid_signature
        cfg=state.settings.copy()
        cfg.excluded_river_links=[guid,guid]
        assert not m.apply_hydrology_runtime_settings(cfg) and m.get_river_carving_count()==n-1
        cfg.excluded_river_links=[]
        assert m.apply_hydrology_runtime_settings(cfg,True)
        yield from self.published()
        assert m.get_river_carving_count()==n and self.reg.get_modifier(guid)
        assert m.query_local_water(xy).has_water_surface
        assert self.reg.is_foliage_suppressed(xy,self.params.grass_definition)
        assert self.reg.sample_environment_mask(xy).wetness>0
        z=section.water_level_cm+500
        spans,error=m.analyze_road_water_crossings([u.Vector(section.left_edge_cm.x,section.left_edge_cm.y,z),
                                                     u.Vector(section.right_edge_cm.x,section.right_edge_cm.y,z)])
        assert spans and not error
        m.clear_river_carving()
        cleared=m.capture_hydrology_state()
        assert not cleared.published and cleared.settings.enable_hydrology and cleared.grid_signature==0
        assert m.restore_hydrology_state(cleared) and not m.river_carving_pending
        assert m.restore_hydrology_state(state,True)
        cfg.enable_hydrology=False
        assert m.apply_hydrology_runtime_settings(cfg)
        yield
        assert not m.enable_hydrology and not m.capture_hydrology_state().published and m.query_local_water(xy) is None
        assert self.reg.get_modifier(roads.modifiers[0].request.modifier_id)
        for slot in slots:
            assert u.GameplayStatics.delete_game_in_slot(slot,0)
        u.log(f"HY15 restored {n-1} links and road after fresh PIE, rejected invalid input, re-enabled segment, verified masks/crossing, cleared and cancelled pending restore")


run=PersistenceRun(json.loads((folder/"TM_12.json").read_text()),phase)
run.start_run()

