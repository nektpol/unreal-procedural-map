"""Run through Unreal MCP in a disposable DevelopProceduralWorld editor with -PWGTravelVerification."""
import time
import traceback
import unreal as u


def verify():
    assert "-PWGTravelVerification" in u.SystemLibrary.get_command_line()
    w = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    m, = u.GameplayStatics.get_all_actors_of_class(w,u.PWGTerrainManager)
    reg = m.get_editor_property("modifier_registry")

    def wait(done, guard=None):
        deadline = time.monotonic()+90
        while not done():
            assert time.monotonic()<deadline
            if guard:
                guard()
            yield
        if guard:
            guard()

    def snapshot():
        return (sorted(c.get_path_name() for c in u.GameplayStatics.get_all_actors_of_class(w,u.PWGTerrainChunk)),
                m.capture_hydrology_state().export_text(), reg.get_modifier_revision(), m.get_river_carving_count())

    cfg = m.capture_hydrology_state().settings
    cfg.enable_hydrology, cfg.center_region, cfg.excluded_river_links = True,u.IntPoint(0,0),[]
    assert m.apply_hydrology_runtime_settings(cfg, True)
    yield from wait(lambda: not m.river_carving_pending)
    assert not m.river_carving_error
    before = snapshot()
    def isolated():
        assert snapshot()==before

    g,err = m.request_connected_hydrology_grid(u.IntPoint(4,2))
    assert g,err
    yield from wait(lambda: g.get_grid_state()!=u.PWGGridState.PENDING,isolated)
    for i in range(g.get_river_network_summary().segment_count):
        s = g.sample_river_section(i,.5)
        if m.locate_hydrology_region(s.center_cm)==u.IntPoint(4,2) and 2<s.width_meters<30:
            break
    else:
        raise AssertionError("no remote river fixture")
    g.cancel_grid()
    x,y,z = s.center_cm.x,s.center_cm.y,s.water_level_cm
    assert m.query_local_water(s.center_cm) is None
    assert m.get_chunk_at_coordinate(m.get_chunk_coordinate(u.Vector(x,y,z))) is None
    route = [u.Vector2D(x-2500,y),u.Vector2D(x+2500,y)]
    width = 800.

    def ribbon(name, stations, offset=0., half_width=150.):
        sides = []
        for along,height in stations:
            st = u.PWGTravelStation()
            st.left,st.right = u.Vector(x+along,y+offset-half_width,z+height),u.Vector(x+along,y+offset+half_width,z+height)
            sides.append(st)
        r = u.PWGTravelRibbon()
        r.surface_id,r.stations = name,sides
        return r

    def link(name, a, ai, b, bi, both=True):
        f,t = u.PWGTravelAnchor(),u.PWGTravelAnchor()
        f.surface_id,f.station_index,t.surface_id,t.station_index = a,ai,b,bi
        c = u.PWGTravelConnection()
        c.set_editor_property("from",f)
        c.connection_id,c.to,c.bidirectional = name,t,both
        return c

    def net(surfaces,links):
        n = u.PWGTravelNetwork()
        n.surfaces,n.connections = surfaces,links
        return n

    def direct(path, full_width):
        hit,err = m.query_authored_travel(path,full_width)
        assert not err,err
        isolated()
        return hit

    def request(path):
        q,err = m.request_travel_corridor(path,width)
        assert q and not err,err
        return q

    def ready(q):
        yield from wait(lambda: q.state!=u.PWGGridState.PENDING,isolated)
        assert q.is_current(),q.diagnostic

    road = ribbon("Road",[(-2400,90),(-1300,95),(-800,100)])
    west = ribbon("ApproachW",[(-800,100),(-400,500)])
    deck = ribbon("Deck",[(-400,500),(400,500)])
    east = ribbon("ApproachE",[(400,500),(800,100)])
    above = ribbon("Upper",[(-250,1200),(250,1200)])
    verge = ribbon("Side", [(-300,280),(300,280)], 300, 30)
    tags = u.GameplayTagContainer()
    tags.import_text('(GameplayTags=((TagName="Building")))')
    deck.tags = tags
    assert "Building" in tags.export_text()
    links = [link("RoadToRamp","Road",2,"ApproachW",0),link("Entry","ApproachW",1,"Deck",0,False),
             link("Exit","Deck",1,"ApproachE",0)]
    surfaces = [road,west,deck,east,above,verge]
    outside = request([u.Vector2D(v.x,v.y+50000) for v in route])
    q0 = request(route)
    yield from ready(q0)
    yield from ready(outside)
    water = [v.export_text() for v in q0.water_sections]
    assert water and any(v.distance_cm.x<=2500<=v.distance_cm.y for v in q0.water_sections)
    preset = u.new_object(u.PWGTravelNetworkPreset)
    preset.network = net(surfaces,links)
    assert m.apply_authored_travel_network(preset.network) is not None
    assert not q0.is_current() and outside.is_current()
    q = request(route)
    yield from ready(q)
    facts = q.authored_travel
    assert facts.export_text()==direct(route,width).export_text()
    assert [v.export_text() for v in q.water_sections]==water
    def sections(facts):
        return sorted((str(h.surface_id),h.distance_cm.x,h.distance_cm.y,h.elevation_cm.x,h.elevation_cm.y)
                      for h in facts.center_sections)
    def heights(name,d):
        return [v0+(d-lo)/(hi-lo)*(v1-v0) for n,lo,hi,v0,v1 in sections(facts) if n==name and lo<=d<=hi]
    for name,d,expected in (("Road",650,92.5),("ApproachW",1850,250),("Deck",2450,500),
                            ("Upper",2450,1200),("ApproachE",3050,350)):
        values = heights(name,d)
        assert values and all(abs(v-z-expected)<.01 for v in values),(name,d,values)
    assert all(v.tags.export_text()==tags.export_text() for v in facts.center_sections if str(v.surface_id)=="Deck")
    assert "Side" in {str(v.surface_id) for v in facts.corridor_spans} and not heights("Side",2500)
    assert {str(v.connection.connection_id) for v in facts.connections}=={"Entry","Exit","RoadToRamp"}
    entry, = [v for v in facts.connections if str(v.connection.connection_id)=="Entry"]
    assert not entry.connection.bidirectional and abs(entry.from_cm.z-z-500)<.01
    back = direct(route[::-1],width)
    norm = sorted((n,5000-b,5000-a,z1,z0) for n,a,b,z0,z1 in sections(back))
    for a,b in zip(sections(facts),norm,strict=True):
        assert a[0]==b[0] and max(abs(i-j) for i,j in zip(a[1:],b[1:]))<.001
    assert m.apply_authored_travel_network(net(surfaces[::-1],links[::-1])) is not None and q.is_current()
    saved = m.capture_authored_travel_network()
    # A second manager can query only authored surfaces, with no hydrology configured.
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    standalone = actors.spawn_actor_from_class(u.PWGTerrainManager,u.Vector(0,0,0),transient=True)
    try:
        standalone.hydrology_library = None
        assert standalone.apply_authored_travel_network(saved) is not None
        independent,err = standalone.query_authored_travel(route,width)
        assert not err and independent.export_text()==facts.export_text()
        limit = standalone.travel_settings
        limit.max_authored_candidates = 1
        standalone.travel_settings = limit
        assert standalone.query_authored_travel(route,width) is None
    finally:
        actors.destroy_actor(standalone)
    m.apply_authored_travel_network(net([ribbon("Bad",[(0,1),(1,2)])],[link("Invalid","Bad",99,"Deck",0)]))
    assert saved.export_text()==m.capture_authored_travel_network().export_text() and q.is_current()
    pending = request(route)
    changed = ribbon("Deck",[(-400,750),(400,750)])
    changed.tags = tags
    assert m.apply_authored_travel_network(net([changed],[])) is not None
    assert pending.state==u.PWGGridState.STALE and not q.is_current() and outside.is_current()
    changed_entry, = [v for v in direct(route,width).connections if str(v.connection.connection_id)=="Entry"]
    assert abs(changed_entry.to_cm.z-z-750)<.01 and abs(changed_entry.from_cm.z-z-500)<.01
    assert m.remove_authored_travel_surface("Deck")
    assert not q.is_current() and outside.is_current()
    removed = request(route)
    yield from ready(removed)
    assert [v.export_text() for v in removed.water_sections]==water
    assert "Deck" not in {str(v.surface_id) for v in removed.authored_travel.center_sections}
    assert [str(v.connection.connection_id) for v in removed.authored_travel.connections]==["RoadToRamp"]
    assert m.apply_authored_travel_network(saved) is not None
    assert direct(route,width).export_text()==facts.export_text()
    assert m.remove_authored_travel_connection("Entry")
    assert "Entry" not in {str(v.connection.connection_id) for v in direct(route,width).connections}
    assert m.query_local_water(s.center_cm) is None
    isolated()
    u.log(f"TR04 PASS remote road, two ramps, stacked decks, {len(water)} water sections; "
          f"explicit entrance direction, width, tags, reversal, atomic edits, removal, restore, {len(before[0])} terrain chunks")


run = verify()
def tick(dt):
    try:
        next(run)
        return
    except StopIteration:
        pass
    except Exception:
        u.log_error("TR04 FAIL "+traceback.format_exc())
    u.unregister_slate_post_tick_callback(handle)


handle = u.register_slate_post_tick_callback(tick)
