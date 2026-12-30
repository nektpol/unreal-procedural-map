"""Run in the disposable travel verification editor. The consumer here is game-independent."""
import runpy
import time
from pathlib import Path
import unreal as u


def transition(world, manager, walker, route, settings, x, y, low, high, wait):
    camera = u.GameplayStatics.get_player_pawn(world, 0)
    origin = camera.get_actor_location()
    move = walker.character_movement
    controller = walker.get_controller()
    if not controller:
        walker.spawn_default_controller()
        controller = walker.get_controller()
    assert isinstance(controller, u.AIController)
    hydro = manager.capture_hydrology_state().export_text()
    state = u.PWGLocalHandoffState
    replay = []
    for surface, elevation in (("ProbeUpper", high), ("ProbeLower", low), ("ProbeUpper", high)):
        controller.stop_movement()
        move.disable_movement()
        walker.mesh.set_component_tick_enabled(False)
        walker.set_actor_hidden_in_game(True)
        walker.set_actor_enable_collision(False)
        parked = walker.get_actor_location()
        progress = 0
        # The abstract simulation advances in fixed steps, independently of frame time.
        for step in (80, 80, 80, 70):
            progress += step
            sections = [v for v in route.authored_travel.center_sections
                        if str(v.surface_id) == surface and v.distance_cm.x <= progress <= v.distance_cm.y]
            assert sections and all(abs(v.elevation_cm.x-elevation)<.01 for v in sections)
            assert manager.get_chunk_at_location(u.Vector(x,y,elevation)) is None
            assert manager.capture_hydrology_state().export_text() == hydro and route.is_current()
            assert walker.get_actor_location() == parked and not walker.mesh.is_component_tick_enabled()
            yield

        camera.set_actor_location(u.Vector(x,y,origin.z),False,True)
        handoff, err = route.request_local_handoff(progress,surface,settings,walker)
        assert handoff and not err, err
        local_id = None
        try:
            yield from wait(lambda: handoff.check_resume()[0] == state.READY, lambda: handoff.check_resume())
            ready, feet = handoff.check_resume()
            assert ready == state.READY
            returned = camera.get_actor_location()
            assert abs(returned.x-x)<1 and abs(returned.y-y)<1
            assert abs(feet.x-(x+400-progress)) < .01 and abs(feet.y-y)<.01 and abs(feet.z-elevation)<1.
            walker.set_actor_location(feet+u.Vector(0,0,settings.agent_height_cm*.5),False,True)
            walker.set_actor_enable_collision(True)
            walker.set_actor_hidden_in_game(False)
            walker.mesh.set_component_tick_enabled(True)
            move.set_movement_mode(u.MovementMode.MOVE_WALKING)

            local = u.TerrainStreamingSource()
            local.world_location, local.radius = feet, settings.streaming_radius_cm
            local.requires_navigation, local.priority = True, settings.priority
            local_id = manager.register_streaming_source(local, walker)
            assert manager.update_streaming_source(local_id,local)
            handoff.release()
            assert handoff.check_resume()[0] == state.RELEASED
            camera.set_actor_location(origin,False,True)
            # Camera has left again. Only the local consumer now holds this area.
            goal = u.Vector(x-320,y,elevation)
            request = controller.move_to_location(goal, acceptance_radius=8., stop_on_overlap=False,
                                                  use_pathfinding=True, allow_partial_path=False)
            assert request == u.PathFollowingRequestResult.REQUEST_SUCCESSFUL, request
            deadline = time.monotonic()+15
            observed_movement = False
            while controller.get_move_status() != u.PathFollowingStatus.IDLE:
                pos = walker.get_actor_location()
                assert time.monotonic() < deadline, pos
                assert not controller.has_partial_path()
                assert abs(pos.z-settings.agent_height_cm*.5-elevation)<6., pos
                assert manager.get_chunk_at_location(pos)
                assert (camera.get_actor_location()-origin).length() < 1.
                local.world_location = pos
                assert manager.update_streaming_source(local_id,local)
                observed_movement |= abs(pos.x-feet.x)>100
                yield
            pos = walker.get_actor_location()
            assert observed_movement and abs(pos.x-goal.x)<12 and abs(pos.y-y)<12, pos
            base = u.Character.get_movement_base_actor(walker)
            assert base and base.static_mesh_component.component_has_tag(surface), base
            assert manager.capture_hydrology_state().export_text() == hydro
            if surface == "ProbeUpper":
                replay.append((progress,feet.x,feet.y,feet.z))
            u.log(f"TR06 WALK {surface} resumed at {progress} cm, travelled {feet.x-pos.x:.1f} cm on {base.get_name()}")
        finally:
            handoff.release()
            if local_id is not None:
                assert manager.unregister_streaming_source(local_id)
            camera.set_actor_location(origin,False,True)
        move.disable_movement()
        yield from wait(lambda: manager.get_chunk_at_location(u.Vector(x,y,elevation)) is None,
                        lambda: "chunk retained after local source release")
    assert len(replay)==2 and replay[0]==replay[1], replay
    u.log("TR06 PASS cold simulation, camera return, lease transfer, three completed AI walks, exact upper-deck replay and final unload")


fixture = runpy.run_path(str(Path(__file__).with_name("verify_local_handoff.py")),run_name="pwg_handoff_fixture")
fixture["start"](transition)
