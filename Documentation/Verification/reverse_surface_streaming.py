"""Exercise in-flight LOD changes, recycling and restoration in the same PIE session."""
import unreal as u


def reverse():
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()
    assert world and 'UEDPIE_' in world.get_path_name()
    pawn = u.GameplayStatics.get_player_pawn(world,0)
    pawn.set_camera_movement_enabled(False)
    route = [0,24001,23999,36001,35999,48001,47999,72001,71999,96001,95999,
             132001,131999,192001,216000,-216000,0]
    state = dict(frame=0)

    def tick(dt):
        frame = state['frame']
        if not pawn or frame >= 3*len(route):
            u.unregister_slate_post_tick_callback(state['handle'])
            u.log('Surface08 reversal ended')
            return
        if frame%3 == 0:
            pawn.set_actor_location(u.Vector(route[frame//3],0,6192),False,True)
        state['frame'] += 1

    state['handle'] = u.register_slate_post_tick_callback(tick)


reverse()
