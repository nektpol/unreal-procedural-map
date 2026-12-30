"""Run in a fresh development PIE session after creating the six-slice control."""
import unreal as u


def run():
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()
    assert world and 'UEDPIE_' in world.get_path_name()
    manager, = u.GameplayStatics.get_all_actors_of_class(world,u.PWGTerrainManager)
    pc = u.GameplayStatics.get_player_controller(world,0)
    pawn = pc.get_controlled_pawn()
    pawn.set_camera_movement_enabled(False)
    start = u.Vector(0,0,6192)
    original = manager.get_editor_property('surface_library')
    control = u.load_asset('/Game/PWGSurface08Scratch/DA_S08Six')
    assert original and control and original != control
    order = [16,6,6,16,6,16,16,6]
    state = dict(index=-1,frame=541,wait=0)

    def set_library(lib):
        pawn.set_actor_location(start,False,True)
        manager.set_editor_property('surface_library',lib)
        manager.generate_terrain_chunks()

    def finish():
        u.unregister_slate_post_tick_callback(state['handle'])
        if manager:
            set_library(original)
            pawn.set_camera_movement_enabled(True)

    def tick(dt):
        try:
            if state['wait'] > 0:
                state['wait'] -= min(dt,.05)
                return
            f = state['frame']
            if f > 540:
                state['index'] += 1
                if state['index'] == len(order):
                    finish()
                    u.log('Surface08 benchmark finished')
                    return
                set_library(original if order[state['index']]==16 else control)
                state.update(frame=0,wait=3)
                return
            if f == 0:
                lib = manager.get_editor_property('surface_library')
                chunk = manager.get_chunk_at_coordinate(u.IntPoint(0,0))
                mid = chunk.get_editor_property('terrain_mesh').get_material(0)
                assert mid.get_texture_parameter_value('PWGColor') == lib.get_editor_property('base_color_array')
                indices = {i for v in lib.get_editor_property('built_slices').values() for i in (v.primary,v.secondary)}
                assert indices == set(range(order[state['index']]))
                u.log('Surface08 pass %d slices=%d viewport=%s' % (state['index'],order[state['index']],pc.get_viewport_size()))
                u.SystemLibrary.execute_console_command(world,'csvprofile frames=510')
            if 120 <= f <= 480:
                pawn.set_actor_location(u.Vector(400*min(f-120,480-f),0,start.z),False,True)
            state['frame'] += 1
        except Exception:
            finish()
            raise

    state['handle'] = u.register_slate_post_tick_callback(tick)


run()
