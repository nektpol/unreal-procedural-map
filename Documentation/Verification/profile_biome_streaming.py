"""Run during Play In Editor in DevelopProceduralWorld, after the origin has settled."""
import unreal


def measure(u, slow=False):
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()
    assert world and world.get_name().endswith("DevelopProceduralWorld")
    pawn = u.GameplayStatics.get_player_controller(world, 0).get_controlled_pawn()
    assert pawn and "UEDPIE_" in pawn.get_path_name()
    manager, = u.GameplayStatics.get_all_actors_of_class(world, u.PWGTerrainManager)
    assert "UEDPIE_" in manager.get_path_name()
    start = pawn.get_actor_location()
    assert abs(start.x) < 1 and abs(start.y) < 1
    settings = manager.get_editor_property("chunk_generation_parameters")
    grass = settings.grass_definition
    flowers = list(settings.additional_grass_definitions)
    assert grass and flowers
    half = 1200 if slow else 180
    stride = 25 if slow else 400
    cases = ["meadow"] if slow else ["meadow", "bare", "bare", "meadow"]
    state = dict(case=-1, frame=0, wait=0, times=[])

    def configure(enabled):
        settings.set_editor_property("grass_definition", grass if enabled else None)
        settings.set_editor_property("additional_grass_definitions", flowers if enabled else [])
        manager.set_editor_property("chunk_generation_parameters", settings)
        manager.generate_terrain_chunks()

    def tick(dt):
        try:
            if state["wait"] > 0:
                state["wait"] -= min(dt, .05)
                return
            case = state["case"]
            frame = state["frame"]
            if case >= 0:
                if frame == 0:
                    u.log("PWG07 bench start %d %s" % (case, cases[case]))
                    manager.call_method("PrintProfilingStatistics")
                elif frame > 1:
                    state["times"].append(dt * 1000)
                if frame <= 2 * half:
                    x = stride * min(frame, 2 * half - frame)
                    pawn.set_actor_location(u.Vector(x, 0, start.z), False, True)
                    state["frame"] += 1
                    return
                times = sorted(state["times"])
                assert len(times) == 2 * half
                if slow:
                    u.log("PWG07 slow frames over 50 ms (index, ms) " +
                          str([(i, round(t, 2)) for i, t in enumerate(state["times"]) if t > 50]))
                u.log("PWG07 bench end %d %s median=%.2f p95=%.2f max=%.2f over50=%d" %
                      (case, cases[case], times[half - 1], times[int(1.9 * half) - 1], times[-1], sum(t > 50 for t in times)))
                manager.call_method("PrintProfilingStatistics")
            case += 1
            if case == len(cases):
                u.unregister_slate_post_tick_callback(state["handle"])
                pawn.set_actor_location(start, False, True)
                u.log("PWG07 bench finished")
                return
            configure(cases[case] == "meadow")
            state.update(case=case, frame=0, times=[], wait=3)
        except Exception:
            u.unregister_slate_post_tick_callback(state["handle"])
            if pawn:
                pawn.set_actor_location(start, False, True)
                configure(True)
            raise

    state["handle"] = u.register_slate_post_tick_callback(tick)


measure(unreal)
