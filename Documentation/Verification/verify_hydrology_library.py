"""Run with the PWG development level loaded in the editor. Read-only."""
import unreal as u


def verify(manager):
    h = manager.get_editor_property("hydrology_library")
    assert h, "Assign a Hydrology Library on the terrain manager"
    modifiers = manager.get_editor_property("modifier_library")
    errors = h.validate_hydrology(modifiers)
    assert errors is not None and not errors, ("Invalid hydrology library", errors)
    rivers = sorted(h.rivers, key=lambda x:x.minimum_flow)
    lakes = sorted(h.lakes, key=lambda x:x.minimum_elevation_meters)
    assert h.select_river(-1) == rivers[0] and h.select_river(2) == rivers[-1]
    assert h.select_lake(lakes[0].minimum_elevation_meters-1) == lakes[0]
    for r in rivers:
        assert h.select_river(r.minimum_flow) == r
        assert modifiers.resolve_modifier(r.channel_modifier_id)
    for lake in lakes:
        assert h.select_lake(lake.minimum_elevation_meters) == lake
    for item in rivers + lakes + [h.ocean]:
        assert h.find_water_definition(item.water_id) == item
        assert item.appearance and item.environment
    span = h.generation.cells_per_region * h.generation.sample_spacing_meters
    u.log(f"HY01 verified {len(rivers)} rivers, {len(lakes)} lakes and ocean, region span {span} m")


if __name__ == "__main__":
    managers = [actor for actor in u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()
                if isinstance(actor,u.PWGTerrainManager)]
    assert managers, "Open a level containing a PWG manager"
    for actor in managers:
        verify(actor)
