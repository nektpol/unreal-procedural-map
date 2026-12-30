"""Run during fresh Development PIE. See TM_12.md for the two modes."""
from pathlib import Path
import json
import time
import traceback

import unreal as u


def get(obj, name):
    return obj.get_editor_property(name)


def set_props(obj, **kwargs):
    for name, value in kwargs.items():
        obj.set_editor_property(name, value)
    return obj


class Run:
    def __init__(self, cfg, mode):
        self.cfg = cfg
        self.mode = mode
        self.world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()
        assert self.world and "UEDPIE_" in self.world.get_path_name() and self.world.get_name().endswith(cfg["map"])
        self.manager, = u.GameplayStatics.get_all_actors_of_class(self.world, u.PWGTerrainManager)
        self.reg = get(self.manager, "modifier_registry")
        self.lib = get(self.manager, "modifier_library")
        self.params = get(self.manager, "chunk_generation_parameters")
        self.pc = u.GameplayStatics.get_player_controller(self.world, 0)
        self.pawn = self.pc.get_controlled_pawn()
        self.start = self.pawn.get_actor_location()
        assert abs(self.start.x) < 1 and abs(self.start.y) < 1 and not self.reg.get_modifier_count()
        dbg = self.manager.get_terrain_debug_component().get_debug_settings()
        assert not dbg.enabled and not dbg.show_modifiers
        self.requests = {}
        for role, spec in cfg["edits"].items():
            pts = [set_props(u.PWGModifierPoint(), position=u.Vector(*xyz[:2], xyz[2] if len(xyz)>2 else 0))
                   for xyz in spec["points"]]
            req = set_props(u.PWGModifierRequest(), definition_id=spec["key"], points=pts)
            prepared = self.lib.prepare_modifier(req)
            assert prepared and not prepared[1], role
            self.requests[role] = prepared[0].request
        self.iteration = getattr(self, mode)()
        self.capturing = False

    def chunk(self, i=0, j=0):
        return self.manager.get_chunk_at_coordinate(u.IntPoint(i, j))

    def go(self, x):
        self.pawn.set_actor_location(u.Vector(x, 0, self.start.z), False, True)

    def console(self, command):
        u.SystemLibrary.execute_console_command(self.world, command)

    def add(self, roles):
        for role in roles:
            req = self.requests[role]
            result = self.reg.register_modifier(req)
            assert result, (role, str(self.reg.preview_modifier(req)))

    def clear(self):
        for req in self.requests.values():
            self.reg.remove_modifier(req.modifier_id)

    def pending(self):
        return [c for c in u.GameplayStatics.get_all_actors_of_class(self.world, u.PWGTerrainChunk)
                if c.get_owner() == self.manager and c.is_height_refresh_pending()]

    def settle(self, seconds=None):
        end = time.perf_counter() + self.cfg["timeout_seconds"]
        delay = self.cfg["settle_seconds"] if seconds is None else seconds
        stable = 0
        while True:
            yield
            assert time.perf_counter() < end, "streaming timeout"
            delay -= min(self.dt, .05)
            if delay > 0:
                continue
            stable = 0 if self.pending() else stable+1
            if stable >= 3:
                return

    def grid(self):
        total = edited = pixels = 0
        mat = get(self.manager, "surface_material")
        for chunk in u.GameplayStatics.get_all_actors_of_class(self.world, u.PWGTerrainChunk):
            if chunk.get_owner() != self.manager:
                continue
            mesh = get(chunk, "terrain_mesh")
            if not mesh.is_visible() or not mesh.get_num_sections():
                continue
            mid = mesh.get_material(0)
            assert isinstance(mid, u.MaterialInstanceDynamic) and get(mid, "parent") == mat
            tex = mid.get_texture_parameter_value("PWGGrid")
            total += 1
            pixels += tex.blueprint_get_size_x()*tex.blueprint_get_size_y()
            edited += int(tex.blueprint_get_size_x() > mid.get_scalar_parameter_value("PWGCells")+1)
        return total, edited, pixels

    def coarse_library(self):
        # PIE-only counterfactual. Keep full detail on the road and foundation.
        key = self.cfg["edits"]["channel"]["key"]
        source = self.lib.resolve_modifier(key)
        p = get(source, "profile").copy()
        set_props(p, full_resolution_collision=False)
        variant = set_props(u.PWGModifierDefinition(outer=self.manager), profile=p,
                            revision=get(source, "revision"), edge_falloff=get(source, "edge_falloff"),
                            cross_section=get(source, "cross_section"))
        defs = dict(get(self.lib, "definitions"))
        defs[u.Name(key)] = variant
        return set_props(u.PWGModifierLibrary(outer=self.manager), definitions=defs,
                         settings=get(self.lib, "settings"), registry=get(self.lib, "registry"),
                         world_revision=get(self.lib, "world_revision"))

    def ready(self):
        yield from self.settle()
        for attempt in range(10):
            if self.grid()[0] == self.cfg["expected_grids"]:
                return
            yield from self.settle(.5)
        raise AssertionError(("incomplete grids", self.grid()))

    def profile(self):
        p = self.cfg["profile"]
        n = p["leg_frames"]
        frames = p["lead"]+2*n+p["tail"]
        # Keep setup and validation out of the steady-state capture.
        for index, variant in enumerate(p["passes"]):
            assert variant in ("base", "edits", "coarse")
            self.go(0)
            self.clear()
            active = self.coarse_library() if variant == "coarse" else self.lib
            set_props(self.manager, modifier_library=active)
            if variant != "base":
                self.add(self.requests)
            self.manager.generate_terrain_chunks()
            yield from self.ready()
            assert self.reg.get_modifier_count() == (len(self.requests) if variant != "base" else 0)
            grid = self.grid()
            assert bool(grid[1]) == (variant != "base"), grid
            if variant != "base":
                ck = self.cfg["edits"]["channel"]["key"]
                assert get(active.resolve_modifier(ck), "profile").full_resolution_collision == (variant == "edits")
                x = self.cfg["channel_probe_x"]
                errors = [abs(self.trace(x, y)-self.loaded(x, y)) for y in range(-800, 801, 100)]
                u.log(f"TM12 channel trace {variant} max_cm={max(errors):.4f}")
                if variant == "edits":
                    assert max(errors) < self.cfg["height_tolerance_cm"]
            u.log(f"TM12 capture {index} {variant} viewport={self.pc.get_viewport_size()} grids={grid}")
            self.manager.call_method("PrintProfilingStatistics")
            self.manager.call_method("PrintMemoryStatistics")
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
            assert abs(self.pawn.get_actor_location().x) < 1
            self.manager.call_method("PrintProfilingStatistics")

    def start_run(self):
        self.handle = u.register_slate_post_tick_callback(self.tick)
        u.log("TM12 started "+self.mode)

    def tick(self, dt):
        self.dt = dt
        try:
            next(self.iteration)
            return
        except StopIteration:
            success = True
        except Exception:
            u.log_error("TM12 failed "+traceback.format_exc())
            success = False
        u.unregister_slate_post_tick_callback(self.handle)
        if self.world and self.pawn and self.reg:
            if self.capturing:
                self.console("csvprofile stop")
            self.pawn.set_actor_location(self.start, False, True)
            self.clear()
            set_props(self.manager, modifier_library=self.lib)
        u.log(f"TM12 finished {self.mode} success={success}")

    def trace(self, x, y):
        hit = u.SystemLibrary.line_trace_single(self.world, u.Vector(x,y,50000), u.Vector(x,y,-50000),
            u.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], u.DrawDebugTrace.NONE, False)
        assert hit, ("missing collision", x, y)
        return hit.to_tuple()[5].z

    def loaded(self, x, y):
        return self.manager.try_get_terrain_surface_data(u.Vector2D(x,y)).height


    def verts(self, i):
        mesh = get(self.chunk(i), "terrain_mesh")
        if not mesh.is_visible() or not mesh.get_num_sections():
            return []
        return u.ProceduralMeshLibrary.get_section_from_procedural_mesh(mesh, 0)[0]

    def plants(self):
        # Use the same three transforms per active mesh as Surface 08.
        out = []
        for batch in self.chunk().get_components_by_class(u.PWGFoliageComponent):
            n = batch.get_instance_count()
            if n:
                samples = [batch.get_instance_transform(i, True).translation.to_tuple()
                           for i in (0, n//2, n-1)]
                out.append((get(batch, "static_mesh").get_name(), n, samples))
        return sorted(out)

    def edge(self, left, right):
        a = {p.y:p.z for p in left if p.x == self.half}
        b = {p.y:p.z for p in right if p.x == -self.half}
        assert len(a) == self.cells+1 and a.keys() == b.keys()
        assert max(abs(z-b[y]) for y,z in a.items()) < .001
        intervals = self.cfg["edge_intervals"]
        surface = []
        c0, c1 = self.chunk(), self.chunk(1)
        for k in range(intervals+1):
            q = u.Vector2D(self.half, self.half*(2*k/intervals-1))
            layers = []
            for c in (c0, c1):
                blend = c.sample_surface_blend(q)
                assert 0 < len(blend) <= 4 and abs(sum(v.weight for v in blend)-1) < 1e-5
                layers.append([(str(v.surface_id),v.primary_slice,v.secondary_slice,v.weight) for v in blend])
            assert layers[0] == layers[1], ("surface seam", q, layers)
            surface.append(layers[0])
        return a, surface

    def point(self, x, y=0):
        q = u.Vector2D(x,y)
        return self.manager.try_evaluate_procedural_surface_data(q).height

    def compare(self, x, y, collision):
        expected = self.point(x,y)
        assert abs(self.loaded(x,y)-expected) < self.cfg["height_tolerance_cm"], (x,y,expected)
        if collision:
            assert abs(self.trace(x,y)-expected) < self.cfg["height_tolerance_cm"], (x,y,"collision")

    def check_route(self, x):
        assert abs(self.pawn.get_actor_location().x-x) < .1, "viewer moved unexpectedly"
        origin = self.chunk()
        distance = max(abs(x)-self.half, 0)
        q = u.Vector2D(self.half,0)
        assert abs(self.point(self.half)-self.bed) < .001
        assert self.reg.sample_environment_mask(q).wetness == self.wet
        if distance > get(self.manager, "retention_distance"):
            assert not origin and not self.manager.try_get_terrain_surface_data(u.Vector2D(0,0))
            # The positive neighbour can still supply the shared edge after origin recycles.
            seam = self.manager.try_get_terrain_surface_data(q)
            if self.chunk(1):
                assert seam and seam.chunk_coordinate.x == 1 and abs(seam.height-self.bed)<.001
            else:
                assert not seam
            return "recycled"
        assert origin
        lod = next((v.lod_level for v in get(self.manager,"lod_settings")
                    if distance <= v.visible_distance_threshold), None)
        left = self.verts(0)
        collision = self.manager.is_chunk_ready(u.IntPoint(0,0), u.TerrainReadinessType.COLLISION)
        assert collision == (distance <= get(self.manager,"collision_distance")), ("collision range",x)
        if lod is None:
            assert not left and not self.plants()
            return "hidden"
        def count(level):
            return (self.cells//max(1,level*2)-1)**2+4*self.cells
        assert len(left) == count(lod), ("LOD",lod,len(left))
        right = self.verts(1)
        edge = self.edge(left,right)
        assert edge == self.reference, ("LOD changed seam",x)
        self.edges += 1
        for y in range(-800,801,100):
            self.compare(self.half,y,collision and x>=0)
        if x == 0:
            assert self.plants() == self.edited_plants, "foliage changed after travel"
        return f"LOD{lod} collision={collision}"

    def publication(self, offset, role="channel"):
        x,y = (self.half,0) if role=="channel" else self.cfg["road_probe"]
        r = self.requests[role].copy()
        pts = list(r.points)
        for p in pts:
            v = p.position
            set_props(p, position=u.Vector(v.x,v.y+offset,v.z) if role=="channel" else u.Vector(v.x,v.y,v.z+offset))
        set_props(r, points=pts)
        before = self.loaded(x,y)
        start = previous = time.perf_counter()
        assert self.reg.update_modifier(r)
        submit = time.perf_counter()-start
        target = self.point(x,y)
        chunks = self.pending()
        assert self.chunk() in chunks
        if role=="channel":
            assert self.chunk(1) in chunks
        else:
            assert len(chunks)==1, "local road edit refreshed unrelated chunks"
        steps = 0
        worst = 0
        while True:
            flags = [c.is_height_refresh_pending() for c in chunks]
            assert all(flags) or not any(flags), "partial connected publish"
            expected = before if any(flags) else target
            for z in (self.loaded(x,y), self.trace(x,y)):
                assert abs(z-expected) < self.cfg["height_tolerance_cm"], (steps,expected,z)
            if not any(flags):
                break
            assert time.perf_counter()-start < self.cfg["timeout_seconds"]
            yield
            now = time.perf_counter()
            worst = max(worst,now-previous)
            previous = now
            steps += 1
        elapsed = time.perf_counter()-start
        u.log(f"TM12 {role} shift={offset} chunks={len(chunks)} ticks={steps} submit_ms={submit*1000:.3f} "
              f"ready_ms={elapsed*1000:.3f} peak_interval_ms={worst*1000:.3f}")

    def verify(self):
        self.edges = 0
        self.cells = self.params.map_chunk_size-1
        self.half = .5*self.cells*self.params.cell_size*self.params.global_scale
        yield from self.ready()
        base = self.edge(self.verts(0),self.verts(1))
        foliage = self.plants()
        assert foliage
        self.add(["channel"])
        yield from self.ready()
        self.reference = self.edge(self.verts(0),self.verts(1))
        self.edited_plants = self.plants()
        self.bed = self.point(self.half)
        self.wet = self.reg.sample_environment_mask(u.Vector2D(self.half,0)).wetness
        assert self.reference[0] != base[0] and self.reference[1] != base[1] and self.wet > 0
        assert self.edited_plants != foliage
        self.manager.call_method("PrintProfilingStatistics")
        for offset in self.cfg["shifts_cm"]:
            yield from self.publication(offset)
        self.manager.call_method("PrintProfilingStatistics")
        assert self.cfg["shifts_cm"][-1] == 0
        for i,x in enumerate(self.cfg["route"]):
            self.go(x)
            if i == len(self.cfg["route"])-1:
                self.manager.generate_terrain_chunks()
            jump = abs(x-self.cfg["route"][i-1]) > 4*self.half or i == len(self.cfg["route"])-1
            yield from self.settle(None if jump else self.cfg["step_seconds"])
            u.log(f"TM12 route {i} x={x} {self.check_route(x)}")
        self.add(["road","foundation","clearing"])
        yield from self.ready()
        self.manager.call_method("PrintProfilingStatistics")
        for offset in self.cfg["road_raise_cm"]:
            yield from self.publication(offset,"road")
        self.manager.call_method("PrintProfilingStatistics")
        assert self.cfg["road_raise_cm"][-1] == 0
        yield from self.ready()
        mixed = self.plants()
        assert mixed != self.edited_plants
        for x in self.cfg["rapid"]:
            self.go(x)
            for _ in range(self.cfg["reversal_ticks"]):
                yield
        yield from self.ready()
        assert self.plants() == mixed and self.edge(self.verts(0),self.verts(1)) == self.reference
        for name in ("foundation","road"):
            pts = self.requests[name].points
            self.compare(round(sum(p.position.x for p in pts)/len(pts)/100)*100,
                         round(sum(p.position.y for p in pts)/len(pts)/100)*100,True)
        self.clear()
        yield from self.ready()
        assert self.edge(self.verts(0),self.verts(1)) == base and self.plants() == foliage
        assert self.reg.get_modifier_count() == 0 and self.grid()[1] == 0
        u.log(f"TM12 restored edges={self.edges} foliage={[sum(p[1] for p in group) for group in (foliage,self.edited_plants,mixed)]}")


if __name__ == "__main__":
    config = json.loads(Path(__file__).with_name("TM_12.json").read_text(encoding="utf-8"))
    Run(config, globals().get("TM12_MODE", "verify")).start_run()
