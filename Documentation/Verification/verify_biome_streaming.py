"""Run in Unreal Python during Play In Editor in DevelopProceduralWorld, with stock PWG settings."""
import unreal


def verify_streaming(u, surface_check=None):
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()
    assert world and world.get_name().endswith("DevelopProceduralWorld")
    pawn = u.GameplayStatics.get_player_pawn(world, 0)
    assert pawn and pawn == u.GameplayStatics.get_player_controller(world, 0).get_controlled_pawn(), "Use Play, not Simulate"
    manager, = u.GameplayStatics.get_all_actors_of_class(world, u.PWGTerrainManager)
    start = pawn.get_actor_location()
    assert abs(start.x) < 1 and abs(start.y) < 1
    # Centimetres. Cross the first chunk edge, all LOD thresholds and the recycle radius.
    route = [0, 11999, 12001, 23999, 24001, 36001, 48001, 72001, 96001,
             132001, 192001, 216000, 96001, 72001, 48001, 24001, 0, -24001, 0, 0]
    coord = u.IntPoint(0, 0)
    state = dict(index=-1, wait=0, baseline=None, failures=0, edges=0)

    def geometry(chunk):
        mesh = chunk.get_editor_property("terrain_mesh")
        if not mesh.is_visible() or not mesh.get_num_sections():
            return []
        return u.ProceduralMeshLibrary.get_section_from_procedural_mesh(mesh, 0)[0]

    def foliage(chunk):
        batches = []
        for batch in chunk.get_components_by_class(u.PWGFoliageComponent):
            count = batch.get_instance_count()
            if count:
                mesh = batch.get_editor_property("static_mesh").get_name()
                sample = tuple(tuple(round(v, 3) for v in batch.get_instance_transform(i, False).translation.to_tuple())
                               for i in (0, count // 2, count - 1))
                batches.append((mesh, count, sample))
        return sorted(batches)

    def check(x):
        assert abs(pawn.get_actor_location().x - x) < .1, "viewer moved unexpectedly"
        chunk = manager.get_chunk_at_coordinate(coord)
        ready = u.TerrainReadinessType
        mode = u.PWGEnvironmentQueryMode
        sample = manager.try_get_environment_data(u.Vector2D(0, 0))
        assert sample.from_loaded_chunk == (chunk is not None), "wrong surface source"
        if abs(x) > 192000:
            assert not chunk, "origin still assigned"
            u.log("PWG07 x=%d recycled" % x)
            return
        assert chunk, "origin not retained"
        verts = geometry(chunk)
        plants = foliage(chunk)
        collision = manager.is_chunk_ready(coord, ready.COLLISION)
        assert collision == (abs(x) <= 48000), "collision range"
        if abs(x) > 132000:
            assert not verts and not plants, "hidden chunk retained visible data"
            u.log("PWG07 x=%d hidden" % x)
            return
        lod = next(i for i, d in enumerate((24000, 48000, 72000, 96000, 132000)) if abs(x) <= d)
        assert len(verts) == (240 // max(1, lod * 2) - 1) ** 2 + 960, ("LOD", lod, len(verts))
        if surface_check:
            surface_check(manager, chunk, lod, x)
        if abs(x) > 36000:
            assert not plants, "foliage beyond range"
        if x >= 0:
            neighbour = manager.get_chunk_at_coordinate(u.IntPoint(1, 0))
            right = geometry(neighbour)
            a = {p.y: p.z for p in verts if p.x == 12000}
            b = {p.y: p.z for p in right if p.x == -12000}
            assert len(a) == 241 and a.keys() == b.keys(), "edge vertex count"
            assert max(abs(z - b[y]) for y, z in a.items()) < .001, "edge height mismatch"
            state["edges"] += 1
        for offset in (-.25, 0, .25):
            point = u.Vector2D(12000 + offset, 0)
            loaded = manager.try_get_environment_data(point, mode.LOADED_ONLY)
            proc = manager.try_get_environment_data(point, mode.PROCEDURAL_ONLY)
            assert loaded and proc and loaded.dominant_biome_id == proc.dominant_biome_id
            assert abs(loaded.altitude_metres - proc.altitude_metres) < .0001
            assert all(abs(w - proc.biome_weights[k]) < .0001 for k, w in loaded.biome_weights.items())
        if x == 0:
            assert plants
            if state["baseline"] is None:
                state["baseline"] = plants
            assert plants == state["baseline"], "foliage count or sampled transforms changed"
        u.log("PWG07 x=%d LOD=%d instances=%d collision=%s actor=%s" %
              (x, lod, sum(p[1] for p in plants), collision, chunk.get_name()))

    def step(dt):
        try:
            state["wait"] -= min(dt, .05)
            if state["wait"] > 0:
                return
            i = state["index"]
            if i >= 0:
                try:
                    check(route[i])
                except Exception as exc:
                    state["failures"] += 1
                    u.log_warning("PWG07 x=%d failed %r" % (route[i], exc))
            i += 1
            if i == len(route):
                manager.call_method("PrintProfilingStatistics")
                manager.call_method("PrintMemoryStatistics")
                u.log("PWG07 done failures=%d edges=%d" % (state["failures"], state["edges"]))
                u.unregister_slate_post_tick_callback(state["handle"])
                pawn.set_actor_location(start, False, True)
                return
            state["index"] = i
            pawn.set_actor_location(u.Vector(route[i], 0, start.z), False, True)
            if i == len(route) - 1:
                manager.generate_terrain_chunks()
            state["wait"] = 3 if i == len(route) - 1 or (i and abs(route[i] - route[i-1]) > 48000) else 1.2
        except Exception:
            u.unregister_slate_post_tick_callback(state["handle"])
            if pawn:
                pawn.set_actor_location(start, False, True)
            raise

    state["handle"] = u.register_slate_post_tick_callback(step)


verify_streaming(unreal, globals().get("surface_check"))
