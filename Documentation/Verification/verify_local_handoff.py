"""Run in a disposable DevelopProceduralWorld editor using Unreal MCP."""
import time
import traceback
import unreal as u


def verify(transition=None):
    assert "-PWGTravelVerification" in u.SystemLibrary.get_command_line()
    world_sub = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    level = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = world_sub.get_editor_world()
    assert not world_sub.get_game_world()
    manager, = u.GameplayStatics.get_all_actors_of_class(editor, u.PWGTerrainManager)
    x, y = 201125., 1240.
    ground = manager.try_evaluate_procedural_surface_data(u.Vector2D(x, y)).height
    low, high = ground + 600., ground + 1100.
    fixture = []

    def place(cls, z, scale):
        pos = u.Vector(x, y, z)
        actor = actors.spawn_actor_from_class(cls, pos)
        fixture.append(actor)
        actor.set_actor_location(pos, False, True)
        actor.set_actor_scale3d(u.Vector(*scale))
        return actor

    def wait(check, diagnostic):
        end = time.monotonic() + 100
        while not check():
            assert time.monotonic() < end, diagnostic()
            yield

    def ribbon(name, z):
        stations = []
        for dx in (-450., 450.):
            station = u.PWGTravelStation()
            station.left = u.Vector(x+dx, y-300, z)
            station.right = u.Vector(x+dx, y+300, z)
            stations.append(station)
        surface = u.PWGTravelRibbon()
        surface.surface_id, surface.stations = name, stations
        return surface

    try:
        volume = place(u.NavMeshBoundsVolume, ground+400, (15, 15, 20))
        assert volume.get_actor_bounds(False)[1].x >= 600, volume.get_actor_bounds(False)
        mesh = u.load_asset("/Engine/BasicShapes/Cube")
        for name, z in (("ProbeLower",low), ("ProbeUpper",high)):
            deck = place(u.StaticMeshActor, z-10., (10,8,.2))
            component = deck.static_mesh_component
            component.set_static_mesh(mesh)
            component.set_collision_profile_name("BlockAll")
            component.set_editor_property("component_tags",[name])
        standin = place(u.Character, high+250, (1,1,1))
        standin.set_actor_location(u.Vector(x+800,y,high+250), False, True)
        standin.tags = ["PWGTestWalker"]
        level.editor_request_begin_play()
        yield from wait(lambda: world_sub.get_game_world(), lambda: "PIE startup")
        w = world_sub.get_game_world()
        m, = u.GameplayStatics.get_all_actors_of_class(w,u.PWGTerrainManager)
        # Keep the remote chunk outside the fixture's warm retention band after release.
        m.set_editor_property("retention_distance",120000.)
        cfg = m.capture_hydrology_state().settings
        cfg.enable_hydrology = True
        assert m.apply_hydrology_runtime_settings(cfg, True)
        yield from wait(lambda: not m.river_carving_pending, lambda: "hydrology startup")
        net = u.PWGTravelNetwork()
        road = ribbon("ProbeRoad", m.try_evaluate_procedural_surface_data(u.Vector2D(x+90,y)).height)
        road.terrain_supported = True
        net.surfaces = [ribbon("ProbeUpper",high), ribbon("ProbeLower",low), ribbon("ProbeMissing",high), road]
        assert m.apply_authored_travel_network(net) is not None
        path = [u.Vector2D(x+400,y),u.Vector2D(x-400,y)]
        route, err = m.request_travel_corridor(path,100.)
        assert route, err
        yield from wait(lambda: route.state != u.PWGGridState.PENDING, lambda: route.diagnostic)
        assert route.is_current()
        assert m.get_chunk_at_location(u.Vector(x,y,high)) is None
        settings = u.PWGLocalNavigationSettings()
        walker, = u.GameplayStatics.get_all_actors_of_class_with_tag(w,u.Character,"PWGTestWalker")
        walker.character_movement.disable_movement()
        walker.capsule_component.set_capsule_size(settings.agent_radius_cm,settings.agent_height_cm*.5,True)
        if transition:
            yield from transition(w, m, walker, route, settings, x, y, low, high, wait)
            return
        def request(name):
            h, error = route.request_local_handoff(310., name, settings, walker)
            assert h and not error, error
            return h
        S = u.PWGLocalHandoffState
        lower, upper, missing = [request(n) for n in ("ProbeLower","ProbeUpper","ProbeMissing")]
        assert upper.check_resume()[0] != S.READY
        cancelled = request("ProbeUpper")
        cancelled.release()
        assert cancelled.check_resume()[0] == S.RELEASED
        for handle, z in ((lower,low),(upper,high)):
            yield from wait(lambda: handle.check_resume()[0] == S.READY, lambda: (handle.check_resume(),z))
            state, feet = handle.check_resume()
            assert state == S.READY and abs(feet.x-x-90)<.01 and abs(feet.y-y)<.01 and abs(feet.z-z)<1., feet
        # Game-side consumer restores a generic Character on the upper deck.
        feet = upper.check_resume()[1]
        walker.set_actor_location(feet+u.Vector(0,0,settings.agent_height_cm*.5),False,True)
        assert abs(walker.get_actor_location().z-settings.agent_height_cm*.5-high) < 1.
        assert upper.check_resume()[0] == S.READY
        assert missing.check_resume()[0] == S.WAITING_SUPPORT
        # Coarse terrain collision in this fixture differs from sampled ground by ~37 cm.
        settings.support_tolerance_cm = 100.
        terrain = request("None")
        yield from wait(lambda: terrain.check_resume()[0] == S.READY, lambda: terrain.check_resume())
        assert terrain.check_resume()[1].z < low-300
        road_handoff = request("ProbeRoad")
        state, road_feet = road_handoff.check_resume()
        assert state == S.READY and abs(road_feet.z - terrain.check_resume()[1].z) < .01
        road_handoff.release()
        assert m.remove_authored_travel_surface("ProbeMissing")
        assert missing.check_resume()[0] == S.STALE and upper.check_resume()[0] == S.STALE
        lower.release()
        terrain.release()
        yield from wait(lambda: m.get_chunk_at_location(u.Vector(x,y,high)) is None,
                        lambda: "remote chunk still retained after final release")
        u.log("TR05 PASS reversed route, cold streaming, terrain and stacked Recast decks, missing support, release and pending removal")
    finally:
        if world_sub.get_game_world():
            level.editor_request_end_play()
            yield from wait(lambda: not world_sub.get_game_world(), lambda: "end PIE")
        for a in reversed(fixture):
            actors.destroy_actor(a)


def start(transition=None):
    run = verify(transition)
    def tick(dt):
        try:
            next(run)
            return
        except StopIteration:
            pass
        except Exception:
            u.log_error(("TR06" if transition else "TR05")+" FAIL "+traceback.format_exc())
        u.unregister_slate_post_tick_callback(callback)
    callback = u.register_slate_post_tick_callback(tick)


if __name__ != "pwg_handoff_fixture":
    start()
