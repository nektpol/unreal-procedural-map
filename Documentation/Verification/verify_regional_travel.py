"""MCP fixture. Run in a disposable DevelopProceduralWorld editor with -PWGTravelVerification."""
import math
import time
import traceback
import unreal as u


def verify():
    assert "-PWGTravelVerification" in u.SystemLibrary.get_command_line()
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    m, = u.GameplayStatics.get_all_actors_of_class(world, u.PWGTerrainManager)
    reg = m.get_editor_property("modifier_registry")
    wet = u.PWGTravelCoverage.WET
    unknown = u.PWGTravelCoverage.UNKNOWN
    left, right = u.IntPoint(4, 2), u.IntPoint(5, 2)

    def snapshot():
        chunks = u.GameplayStatics.get_all_actors_of_class(world, u.PWGTerrainChunk)
        return (sorted(c.get_path_name() for c in chunks), m.capture_hydrology_state().export_text(),
                reg.get_modifier_revision(), m.get_river_carving_count())

    def wait(done, monitor=None):
        deadline = time.monotonic() + 90
        while not done():
            assert time.monotonic() < deadline
            if monitor is not None:
                assert snapshot() == monitor
            yield

    def publish(center, excluded=()):
        cfg = m.capture_hydrology_state().settings
        cfg.enable_hydrology, cfg.center_region, cfg.excluded_river_links = True, center, list(excluded)
        assert m.apply_hydrology_runtime_settings(cfg, True)
        yield from wait(lambda: not m.river_carving_pending)
        assert not m.river_carving_error, m.river_carving_error

    def query(path, width):
        before = snapshot()
        q, err = m.request_travel_corridor(path, width)
        assert q, err
        yield from wait(lambda: q.state != u.PWGGridState.PENDING, before)
        assert q.state == u.PWGGridState.READY and before == snapshot(), q.diagnostic
        return q

    def merged(ranges):
        result = []
        for a,b in sorted(ranges):
            if b-a <= .001:
                continue
            if result and a <= result[-1][1]+.001:
                result[-1][1] = max(result[-1][1], b)
            else:
                result.append([a,b])
        return result

    def compare_ranges(a,b):
        assert len(a) == len(b), (a,b)
        for x,y in zip(a,b):
            assert max(abs(i-j) for i,j in zip(x,y)) < .01, (x,y)

    yield from publish(u.IntPoint(0,0))
    gen = m.hydrology_library.generation
    # Keep both reference owners resident for an observed warm-cache reversal.
    gen.cache_budget_mi_b = max(gen.cache_budget_mi_b, 512)
    gen.max_cached_grids = max(gen.max_cached_grids, 2)
    stride = gen.sample_spacing_meters*100*gen.cells_per_region
    # Select a deterministic remote boundary with a real river on this development seed.
    for rx,ry in ((4,2),(-3,-2),(4,0),(2,1),(3,3),(-4,1),(2,-2),(3,0),(2,0)):
        left, right = u.IntPoint(rx,ry), u.IntPoint(rx+1,ry)
        seam = (rx+1)*stride-gen.sample_spacing_meters*50
        g, err = m.request_connected_hydrology_grid(left)
        assert g, err
        yield from wait(lambda: g.get_grid_state() != u.PWGGridState.PENDING)
        found = False
        for i in range(g.get_river_network_summary().segment_count):
            a,b = (g.sample_river_section(i,t).center_cm for t in (0,1))
            if (a.x-seam)*(b.x-seam) >= 0 or not (ry+.03)*stride < a.y < (ry+.97)*stride:
                continue
            lo,hi = 0.,1.
            for _ in range(32):
                mid = (lo+hi)/2
                section = g.sample_river_section(i,mid)
                if (section.center_cm.x < seam) == (a.x < seam):
                    lo = mid
                else:
                    hi = mid
            guid = g.get_river_link_id(i)
            y = section.center_cm.y
            found = True
            break
        g.cancel_grid()
        if found:
            break
    else:
        raise AssertionError("missing cross-border river fixture")
    m.clear_hydrology_cache()
    start = seam-.75*stride
    stop = seam+.75*stride
    length = stop-start
    path = [u.Vector2D(x,y) for x in (start,stop)]
    width = 300.
    cfg = m.travel_settings
    cfg.max_regional_windows, cfg.max_ground_samples, cfg.ground_spacing_cm = 8, 1024, stride/20
    m.travel_settings = cfg
    q = yield from query(path,width)
    for owner in (left,right):
        cached,err = m.request_connected_hydrology_grid(owner)
        assert cached and cached.cache_hit, (owner,err)
        cached.cancel_grid()
    back = yield from query(path[::-1],width)
    for name in ("centerline","corridor"):
        spans = getattr(q,name)
        rev = list(reversed(getattr(back,name)))
        assert spans[0].start_cm == 0 and abs(spans[-1].end_cm-length)<.01
        assert all(abs(a.end_cm-b.start_cm)<.001 for a,b in zip(spans,spans[1:]))
        assert all(s.coverage != unknown for s in spans)
        assert [s.coverage for s in spans] == [s.coverage for s in rev]
        compare_ranges([(s.start_cm,s.end_cm) for s in spans], [(length-s.end_cm,length-s.start_cm) for s in rev])
    assert len(q.natural_ground)==len(back.natural_ground)
    for a,b in zip(q.natural_ground,reversed(back.natural_ground)):
        assert a.position_cm == b.position_cm and a.slope_degrees == b.slope_degrees
    water = sorted((s.distance_cm.x,s.distance_cm.y,s.water_level_cm.x,s.water_level_cm.y) for s in q.water_sections)
    reverse_water = sorted((length-s.distance_cm.y,length-s.distance_cm.x,s.water_level_cm.y,s.water_level_cm.x) for s in back.water_sections)
    compare_ranges(water, reverse_water)
    assert water and any(s.coverage == wet and s.start_cm < seam-start+.01 and s.end_cm > seam-start-.01 for s in q.centerline)
    long_start, long_stop = start-2*stride, stop+stride
    extended = yield from query([u.Vector2D(long_start,y),u.Vector2D(long_stop,y)],width)
    assert all(v.coverage != unknown for v in extended.corridor)
    overlap = merged((max(0,s.start_cm+long_start-start),min(length,s.end_cm+long_start-start))
                     for s in extended.centerline if s.coverage == wet)
    compare_ranges(overlap,merged((s.start_cm,s.end_cm) for s in q.centerline if s.coverage==wet))
    overlap_levels = sorted((s.distance_cm.x+long_start-start,s.distance_cm.y+long_start-start,
                             s.water_level_cm.x,s.water_level_cm.y) for s in extended.water_sections
                            if s.distance_cm.x+long_start>=start and s.distance_cm.y+long_start<=stop)
    compare_ranges(overlap_levels,[v for v in water if v[0]>.001 and v[1]<length-.001])
    # A strip can touch two regions even if the whole centerline stays in one.
    edge = [u.Vector2D(seam-10,y+t) for t in (-500.,500.)]
    strip = yield from query(edge,width)
    assert all(v.coverage != unknown for v in strip.corridor)
    border = yield from query([u.Vector2D(seam,y+t) for t in (-500.,500.)],0)
    assert [s.export_text() for s in border.centerline] == [s.export_text() for s in border.corridor]
    # Independently publish each owner and clip the reference to its owned part.
    refs = []
    levels = 0
    for owner,x0,x1 in ((left,start,seam),(right,seam,stop)):
        yield from publish(owner)
        road = [u.Vector(x,y,0) for x in (x0,x1)]
        crossings,err = m.analyze_road_water_crossings(road)
        assert not err,err
        refs.extend((x0-start+c.start_distance_cm,x0-start+c.end_distance_cm) for c in crossings)
        for s in q.water_sections:
            mid = (s.distance_cm.x+s.distance_cm.y)/2
            if not x0 < start+mid < x1:
                continue
            hit = m.query_local_water(u.Vector2D(start+mid,y))
            assert hit and hit.has_water_surface
            # The published point query selects the uppermost overlapping surface.
            cover = [p for p in q.water_sections if p.distance_cm.x<=mid<=p.distance_cm.y]
            def at(p):
                t = (mid-p.distance_cm.x)/(p.distance_cm.y-p.distance_cm.x)
                return p.water_level_cm.x+t*(p.water_level_cm.y-p.water_level_cm.x)
            assert abs(hit.water_level_cm-max(map(at,cover)))<.01
            levels += 1
    expected = merged((s.start_cm,s.end_cm) for s in q.centerline if s.coverage==wet)
    compare_ranges(expected,merged(refs))
    assert levels > 0
    # Commit the global exclusion at the control center, then reread the remote route.
    yield from publish(u.IntPoint(0,0),[guid])
    changed = yield from query(path,width)
    assert [s.export_text() for s in q.water_sections] != [s.export_text() for s in changed.water_sections]
    yield from publish(u.IntPoint(0,0))
    m.clear_hydrology_cache()
    restored = yield from query(path,width)
    assert [s.export_text() for s in restored.water_sections] == [s.export_text() for s in q.water_sections]
    u.log(f"TR02 PASS owners {left} and {right}, {(long_stop-long_start)/100:.0f} m extension, "
          f"{len(expected)} wet spans, {levels} owner-reference levels, warm reversal, exclusion and restoration")


run = verify()
def tick(dt):
    try:
        next(run)
        return
    except StopIteration:
        pass
    except Exception:
        u.log_error("TR02 FAIL "+traceback.format_exc())
    u.unregister_slate_post_tick_callback(handle)


handle = u.register_slate_post_tick_callback(tick)
