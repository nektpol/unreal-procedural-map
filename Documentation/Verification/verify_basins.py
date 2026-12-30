"""Run in fresh development PIE. Check regional spill levels against an independent minimax search."""
from pathlib import Path
import heapq
import json
import math
import runpy
import unreal as u

folder = Path(__file__).parent
drainage = runpy.run_path(str(folder/"verify_drainage.py"))


def record(c):
    return (c.basin_index, c.surface_elevation_meters, c.depth_meters,
            c.sea_connected, drainage["record"](c.flow))


class BasinRun(drainage["DrainageRun"]):
    def inspect(self, g):
        lib = self.manager.hydrology_library
        d = lib.drainage
        n = g.cells_per_region
        area = (g.spacing_cm/100.)**2
        total, lakes, summary = g.get_basin_summary()
        assert g.read_basin(total) is None and g.read_basin_cell(-1,0) is None
        basins = [g.read_basin(i) for i in range(total)]
        members = [[] for _ in basins]
        height, levels, cells = {}, {}, {}
        heap = []
        origin = g.read_grid_node(0,0)[0]
        steps = [(1,0),(-1,0),(0,1),(0,-1)]
        if d.allow_diagonal_flow:
            steps += [(1,1),(1,-1),(-1,1),(-1,-1)]
        for y in range(-1,n+1):
            if y%4==0:
                yield
            for x in range(-1,n+1):
                k = x,y
                if x<0 or y<0 or x==n or y==n:
                    pos = origin + u.Vector2D(x*g.spacing_cm,y*g.spacing_cm)
                    levels[k] = self.manager.sample_natural_hydrology(pos).altitude_meters
                    heapq.heappush(heap,(levels[k],k))
                else:
                    height[k] = g.read_grid_node(x,y)[1].altitude_meters
                    cells[k] = record(g.read_basin_cell(x,y))
        while heap:
            h,k = heapq.heappop(heap)
            if levels[k]!=h:
                continue
            for dx,dy in steps:
                q = k[0]+dx,k[1]+dy
                if q in height:
                    cost = max(h,height[q])
                    if cost<levels.get(q,math.inf):
                        levels[q] = cost
                        heapq.heappush(heap,(cost,q))
        terminal = sea_count = 0
        for k,(idx,surface,depth,sea,flow) in cells.items():
            assert surface == max(0.,levels[k]) and sea == (levels[k]<=0)
            assert abs(surface-height[k]-depth)<.0001
            sea_count += int(sea)
            assert (idx>=0) == (depth>0 and not sea)
            if idx>=0:
                members[idx].append(k)
            dx,dy,ox,oy,path,grade,num,_,_,_ = flow
            dest = k[0]+dx,k[1]+dy
            if path==u.PWGFlowPath.INTERNAL:
                assert dest in height and cells[dest][1]<=surface
                assert cells[dest][4][2:4]==(ox,oy) and cells[dest][4][6]>num
            else:
                terminal += num
                assert k==(ox,oy)
                if path==u.PWGFlowPath.REGION_EXIT:
                    assert dest not in height and levels[dest]<=surface
                else:
                    assert sea or (idx>=0 and basins[idx].closed)
        assert terminal == n*n
        assert math.isclose(summary.generated_runoff_km2,summary.exit_runoff_km2+summary.sink_runoff_km2)
        assert math.isclose(summary.generated_runoff_km2,g.get_drainage_summary().generated_runoff_km2)
        selected = 0
        for i,b in enumerate(basins):
            if i%100==0:
                yield
            group = members[i]
            p = b.spill_from.x,b.spill_from.y
            q = b.spill_to.x,b.spill_to.y
            assert p in group and q not in group and (q[0]-p[0],q[1]-p[1]) in steps
            assert levels[q]==b.spill_elevation_meters and all(levels[k]==levels[q] for k in group)
            assert len(group)*area==b.area_m2
            assert math.isclose(sum(cells[k][2]*area for k in group),b.capacity_m3)
            assert max(cells[k][2] for k in group)==b.max_depth_meters
            profile = lib.select_lake(b.spill_elevation_meters)
            eligible = (b.area_m2>=d.minimum_lake_area_m2 and
                        d.minimum_lake_depth_meters<=b.max_depth_meters<=profile.maximum_depth_meters)
            assert str(b.lake_id)==(str(profile.water_id) if eligible else "None")
            selected += int(eligible)
        assert selected==lakes
        single = sum(len(members[i])==1 and str(b.lake_id)!="None" for i,b in enumerate(basins))
        u.log(f"HY04 region={g.region.x},{g.region.y} basins={total} lakes={lakes} single={single} sea={sea_count} cells={terminal} candidates={summary.potential_channel_cells}")
        return cells

    def test(self):
        yield from self.ready()
        a = yield from self.fetch(-1,-1)
        cells = yield from self.inspect(a)
        a.cancel_grid()
        other = yield from self.fetch(0,0)
        yield from self.inspect(other)
        other.cancel_grid()
        x,y = self.cfg["road_probe"]
        before = self.loaded(x,y)
        self.add(["road"])
        yield from self.ready()
        assert abs(self.loaded(x,y)-before)>self.cfg["height_tolerance_cm"]
        again = yield from self.fetch(-1,-1)
        for j in range(again.cells_per_region):
            if j%4==0:
                yield
            for i in range(again.cells_per_region):
                assert cells[i,j] == record(again.read_basin_cell(i,j))
        again.cancel_grid()
        self.clear()
        yield from self.ready()
        assert abs(self.loaded(x,y)-before)<self.cfg["height_tolerance_cm"]
        u.log(f"HY04 road invariant={len(cells)}")


if __name__ == "__main__":
    run = BasinRun(json.loads((folder/"TM_12.json").read_text(encoding="utf-8")), "test")
    run.start_run()
