"""Run via Unreal Python in a disposable DevelopProceduralWorld editor with -PWGTravelVerification."""
import math
import time
import traceback
import unreal as u


def verify():
    assert "-PWGTravelVerification" in u.SystemLibrary.get_command_line()
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    m, = u.GameplayStatics.get_all_actors_of_class(world, u.PWGTerrainManager)
    reg = m.get_editor_property("modifier_registry")
    remote = u.IntPoint(4, 2)

    def chunks():
        return sorted((c.get_path_name(), c.get_actor_location().to_tuple())
                      for c in u.GameplayStatics.get_all_actors_of_class(world, u.PWGTerrainChunk))

    def snapshot():
        return (chunks(), m.capture_hydrology_state().export_text(), reg.get_modifier_revision(),
                m.get_river_carving_count())

    def wait(predicate):
        deadline = time.monotonic() + 90
        while not predicate():
            assert time.monotonic() < deadline, "timed out"
            yield

    def publish(center):
        cfg = m.capture_hydrology_state().settings
        cfg.enable_hydrology = True
        cfg.center_region = center
        assert m.apply_hydrology_runtime_settings(cfg, True)
        yield from wait(lambda: not m.river_carving_pending)
        assert not m.river_carving_error, m.river_carving_error

    def request(path, width, after_cancel=False):
        deadline = time.monotonic() + 90
        while True:
            q, error = m.request_travel_corridor(path, width)
            if q:
                assert not error
                break
            assert after_cancel and "budget exhausted" in error and time.monotonic() < deadline, error
            assert snapshot() == before
            yield
        while q.state == u.PWGGridState.PENDING:
            assert time.monotonic() < deadline
            assert snapshot() == before
            yield
        assert q.state == u.PWGGridState.READY, q.diagnostic
        assert snapshot() == before
        return q

    yield from publish(u.IntPoint(0, 0))
    before = snapshot()
    g, error = m.request_connected_hydrology_grid(remote)
    assert g, error
    yield from wait(lambda: g.get_grid_state() != u.PWGGridState.PENDING)
    for i in range(g.get_river_network_summary().segment_count):
        s = g.sample_river_section(i, .5)
        if m.locate_hydrology_region(s.center_cm) == remote and 2 < s.width_meters < 30:
            break
    else:
        raise AssertionError("no crossing fixture")
    g.cancel_grid()
    m.clear_hydrology_cache()
    x, y = s.center_cm.x, s.center_cm.y
    dx, dy = s.right_edge_cm.x-s.left_edge_cm.x, s.right_edge_cm.y-s.left_edge_cm.y
    width = math.hypot(dx, dy)
    def point(a, b=0):
        return u.Vector2D(x+a*dx-b*dy, y+a*dy+b*dx)
    path = [point(-2), point(2)]
    assert m.locate_hydrology_region(path[0]) == remote
    assert m.query_local_water(s.center_cm) is None
    assert m.get_chunk_at_coordinate(m.get_chunk_coordinate(u.Vector(x, y, 0))) is None
    settings = m.travel_settings
    settings.ground_spacing_cm = 10000000
    m.travel_settings = settings
    cancelled, error = m.request_travel_corridor(path, width)
    assert cancelled, error
    cancelled.cancel()
    assert cancelled.state == u.PWGGridState.CANCELLED and snapshot() == before
    q = yield from request(path, width, after_cancel=True)
    wet = u.PWGTravelCoverage.WET
    dry = u.PWGTravelCoverage.DRY
    assert len(q.natural_ground) == 2 and [v.coverage for v in q.centerline] == [dry, wet, dry]
    for p, sample in zip(path, q.natural_ground):
        ground = m.try_evaluate_original_surface_data(p)
        assert abs(ground.height-sample.position_cm.z) < .01 and abs(ground.slope_degrees-sample.slope_degrees) < .001
    again = yield from request(path, width)
    assert [v.export_text() for v in q.centerline] == [v.export_text() for v in again.centerline]
    beside = yield from request([point(.8, -.05), point(.8, .05)], width)
    assert all(v.coverage == dry for v in beside.centerline) and any(v.coverage == wet for v in beside.corridor)
    outside = yield from request([path[0], u.Vector2D(x+5000000, y)], 0)
    assert outside.centerline[-1].coverage == u.PWGTravelCoverage.UNKNOWN
    settings.ground_spacing_cm = 1
    settings.max_ground_samples = 2
    m.travel_settings = settings
    budget = yield from request(path, width)
    assert len(budget.centerline) == 1 and budget.centerline[0].coverage == u.PWGTravelCoverage.UNKNOWN
    assert budget.diagnostic and not budget.natural_ground
    assert m.query_local_water(s.center_cm) is None
    # Independent reference, after the isolation assertions.
    yield from publish(remote)
    ref, error = m.analyze_road_water_crossings([u.Vector(p.x, p.y, 0) for p in path])
    assert ref and not error and m.query_local_water(s.center_cm).has_water_surface
    hit = q.centerline[1]
    assert abs(hit.start_cm-min(v.start_distance_cm for v in ref)) < .01
    assert abs(hit.end_cm-max(v.end_distance_cm for v in ref)) < .01
    u.log(f"TR01 PASS region (4,2), {len(before[0])} unchanged terrain chunks, crossing "
          f"{hit.start_cm:.2f}..{hit.end_cm:.2f} cm between two natural ground samples")


run = verify()
def tick(dt):
    try:
        next(run)
        return
    except StopIteration:
        pass
    except Exception:
        u.log_error("TR01 FAIL " + traceback.format_exc())
    u.unregister_slate_post_tick_callback(handle)


handle = u.register_slate_post_tick_callback(tick)
