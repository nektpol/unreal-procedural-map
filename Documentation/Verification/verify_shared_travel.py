"""Verify travel scheduling in an isolated DevelopProceduralWorld editor with -PWGTravelVerification."""
import time
import traceback
import unreal as u


def verify():
    assert "-PWGTravelVerification" in u.SystemLibrary.get_command_line()
    w = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    m, = u.GameplayStatics.get_all_actors_of_class(w,u.PWGTerrainManager)
    reg = m.get_editor_property("modifier_registry")
    budget = u.new_object(u.PWGTravelBudgetProfile)
    budget.max_active_regions = 1
    budget.max_pending_requests = 4
    budget.max_steps_per_tick = 1
    budget.river_links_per_step = 96
    m.travel_budget_profile = budget
    m.invalidate_travel_data()
    origin = u.IntPoint(0,0)
    remote = u.IntPoint(4,2)

    def world_state():
        return (sorted(c.get_path_name() for c in u.GameplayStatics.get_all_actors_of_class(w,u.PWGTerrainChunk)),
                m.capture_hydrology_state().export_text(), reg.get_modifier_revision(), m.get_river_carving_count())

    def wait(done, expected=None):
        deadline = time.monotonic()+90
        while not done():
            assert time.monotonic()<deadline
            stats = m.get_travel_stats()
            assert stats.active_regions<=budget.max_active_regions
            assert stats.cached_index_bytes<=budget.index_cache_mi_b*1024*1024
            if expected is not None:
                assert world_state()==expected
            yield
        if expected is not None:
            assert world_state()==expected

    def publish(excluded):
        cfg = m.capture_hydrology_state().settings
        cfg.enable_hydrology, cfg.center_region, cfg.excluded_river_links = True,origin,excluded
        assert m.apply_hydrology_runtime_settings(cfg, True)
        yield from wait(lambda: not m.river_carving_pending)
        assert not m.river_carving_error

    def request(path):
        q,err = m.request_travel_corridor(path,100)
        assert q and not err,err
        return q

    def ready(*handles):
        before = world_state()
        yield from wait(lambda: all(q.state!=u.PWGGridState.PENDING for q in handles), before)
        for q in handles:
            assert q.state==u.PWGGridState.READY and q.is_current(),q.diagnostic

    def signature(q):
        return [[v.export_text() for v in group] for group in
                (q.centerline,q.corridor,q.water_sections,q.natural_ground)]

    yield from publish([])
    grid,err = m.request_connected_hydrology_grid(remote)
    assert grid,err
    yield from wait(lambda: grid.get_grid_state()!=u.PWGGridState.PENDING)
    for i in range(grid.get_river_network_summary().segment_count):
        s = grid.sample_river_section(i,.5)
        if m.locate_hydrology_region(s.center_cm)==remote and 2<s.width_meters<30:
            break
    else:
        raise AssertionError("no crossing fixture")
    guid = grid.get_river_link_id(i)
    grid.cancel_grid()
    m.clear_hydrology_cache()
    p = s.center_cm
    x,y = p.x,p.y
    dx,dy = s.right_edge_cm.x-s.left_edge_cm.x,s.right_edge_cm.y-s.left_edge_cm.y
    route = [u.Vector2D(x+t*dx,y+t*dy) for t in (2,-2)]
    far = [u.Vector2D(v.x,v.y+50000) for v in route]
    stride = m.hydrology_library.generation.sample_spacing_meters*100*m.hydrology_library.generation.cells_per_region
    other = [u.Vector2D(v.x+stride,v.y) for v in route]
    assert m.query_local_water(p) is None
    before = world_state()
    base = m.get_travel_stats()
    a,b,c,d = [request(path) for path in (route,far,route,other)]
    denied,err = m.request_travel_corridor(route,100)
    assert not denied and "limit" in err
    yield from wait(lambda: m.get_travel_stats().active_regions==1,before)
    c.cancel()
    yield from ready(a,b,d)
    assert c.state==u.PWGGridState.CANCELLED
    stats = m.get_travel_stats()
    assert stats.regional_builds-base.regional_builds==2 and stats.shared_deliveries>base.shared_deliveries
    assert stats.cached_index_bytes>0 and world_state()==before
    reference = signature(a)
    again = request(route)
    yield from ready(again)
    assert signature(again)==reference and m.get_travel_stats().cached_index_hits>stats.cached_index_hits

    # Register a generic polygon over one route while a matching refresh is pending.
    pending = request(route)
    modifier = u.PWGModifierRequest()
    modifier.definition_id = "Clearing"
    points = []
    for ox,oy in ((-500,-500),(500,-500),(500,500),(-500,500)):
        point = u.PWGModifierPoint()
        point.position = u.Vector(x+ox,y+oy,0)
        points.append(point)
    modifier.points = points
    prepared,err = m.modifier_library.prepare_modifier(modifier)
    assert prepared and not err,err
    assert reg.register_modifier(prepared.request,True)
    assert all(q.state==u.PWGGridState.STALE and not q.is_current() for q in (a,again,pending))
    assert b.is_current() and d.is_current()
    a,err = a.refresh()
    assert a and not err
    yield from ready(a)
    assert signature(a)==reference
    assert reg.remove_modifier(prepared.request.modifier_id)
    assert not a.is_current() and b.is_current()
    yield from publish([guid])
    assert not b.is_current() and not d.is_current()
    edited,err = a.refresh()
    assert edited and not err
    yield from ready(edited)
    assert signature(edited)!=reference
    yield from publish([])
    budget.index_cache_mi_b = 0
    budget.max_steps_per_tick = 6
    budget.river_links_per_step = 384
    budget.shore_rows_per_step = 11
    uncached = request(route)
    yield from ready(uncached)
    assert signature(uncached)==reference and m.get_travel_stats().cached_index_bytes==0
    again = request(route)
    yield from ready(again)
    assert signature(again)==reference and m.query_local_water(p) is None
    # Measure each index, then allow either one to fit but not both.
    budget.index_cache_mi_b = 64
    sizes = []
    for path in (route,other):
        m.clear_travel_index_cache()
        item = request(path)
        yield from ready(item)
        sizes.append(m.get_travel_stats().cached_index_bytes)
    budget.index_cache_mi_b = (max(sizes)+1048575)//1048576
    assert 0<budget.index_cache_mi_b*1048576<sum(sizes),sizes
    m.clear_travel_index_cache()
    initial_builds = m.get_travel_stats().regional_builds
    for path in (route,other,route):
        item = request(path)
        yield from ready(item)
    assert m.get_travel_stats().regional_builds==initial_builds+3
    assert signature(item)==reference
    # A sole subscriber can abandon a cold build and release the slot.
    m.clear_travel_index_cache()
    abandoned = request(other)
    yield from wait(lambda: m.get_travel_stats().active_regions==1,world_state())
    abandoned.cancel()
    assert m.get_travel_stats().active_regions==0
    u.log(f"TR03 PASS 4 subscribers, 2 regional builds, shared cancellation, {stats.cached_index_bytes} cached bytes, "
          "bounded admission, selective staleness, refreshed exclusions, uncached deterministic replay, isolated world")


run = verify()
def tick(dt):
    try:
        next(run)
        return
    except StopIteration:
        pass
    except Exception:
        u.log_error("TR03 FAIL "+traceback.format_exc())
    u.unregister_slate_post_tick_callback(handle)


handle = u.register_slate_post_tick_callback(tick)
