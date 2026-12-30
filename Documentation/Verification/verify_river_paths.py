"""Run in fresh development PIE. Check the connected refined paths, then force a rebuild with a road."""
from pathlib import Path
import math
import json
import runpy
import unreal as u

folder = Path(__file__).parent
grid = runpy.run_path(str(folder/"verify_connected_grid.py"))


def point(v):
    return v.x,v.y


def distance(a,b):
    return math.hypot(a.x-b.x,a.y-b.y)


def shape(s):
    return (s.width_meters,s.depth_meters,s.bank_width_meters,s.speed_meters_per_second,
            str(s.river_id),str(s.channel_modifier_id))


class PathsRun(grid["ConnectedRun"]):
    def sections(self,g):
        count = g.get_river_network_summary().segment_count
        assert count>0 and g.sample_river_section(count,0.) is None
        assert g.sample_river_section(0,-.01) is None and g.get_river_path_info(-1) is None
        d = self.manager.hydrology_library.drainage
        rows = []
        total = 0.
        joins = seams = shifted = 0
        for i in range(count):
            if i%16==0:
                yield
            e = g.read_river_segment(i)
            length,intervals = g.get_river_path_info(i)
            assert intervals>0 and length>0
            total += length
            a = g.sample_river_section(i,0.)
            b = g.sample_river_section(i,1.)
            m = g.sample_river_section(i,.5)
            node = g.read_grid_node(e.from_cell.x,e.from_cell.y)[0]
            offset = distance(a.center_cm,node)
            assert offset<=d.meander_amplitude_cells*g.spacing_cm+.001
            if e.upstream_count!=1:
                assert offset<.001
            if offset>.001:
                shifted += 1
            if e.downstream_index>=0:
                nxt = g.sample_river_section(e.downstream_index,0.)
                assert point(b.center_cm)==point(nxt.center_cm) and shape(b)==shape(nxt)
                downstream = g.read_river_segment(e.downstream_index)
                if downstream.upstream_count==1:
                    assert distance(b.tangent,nxt.tangent)<1.e-6
                    assert distance(b.right_bank_cm,nxt.right_bank_cm)<.001
                else:
                    joins += 1
                if g.grid_to_region_cell(e.from_cell)[0]!=g.grid_to_region_cell(e.to_cell)[0]:
                    seams += 1
            else:
                target = node+u.Vector2D((e.to_cell.x-e.from_cell.x)*g.spacing_cm,
                                         (e.to_cell.y-e.from_cell.y)*g.spacing_cm)
                assert distance(b.center_cm,target)<.001
            assert 0<m.depth_meters<=d.maximum_carve_meters and m.width_meters>0
            assert abs(m.right.x*m.tangent.x+m.right.y*m.tangent.y)<1.e-6
            assert math.isclose(distance(m.left_edge_cm,m.right_edge_cm),100*m.width_meters,abs_tol=.001)
            assert math.isclose(distance(m.right_edge_cm,m.right_bank_cm),100*m.bank_width_meters,abs_tol=.001)
            center,bed,weight = g.sample_river_offset(i,.5,0.)
            assert point(center)==point(m.center_cm) and bed==m.depth_meters and weight==1.
            left,edge,weight = g.sample_river_offset(i,.5,-m.width_meters/2)
            assert distance(left,m.left_edge_cm)<.001 and edge==0
            right,edge,weight = g.sample_river_offset(i,.5,m.width_meters/2+m.bank_width_meters)
            assert distance(right,m.right_bank_cm)<.001 and edge==0 and (weight<1.e-6 or not m.bank_width_meters)
            last = a.center_cm
            samples = []
            for k in range(intervals+1):
                s = g.sample_river_section(i,k/intervals)
                assert distance(s.center_cm,last)<=100*d.section_spacing_meters+.001
                samples.append((point(s.center_cm),point(s.tangent),shape(s)))
                last = s.center_cm
            rows.append((length,samples))
        u.log(f"HY08 paths={count} samples={sum(len(r[1]) for r in rows)} meters={total:.2f} shifted={shifted} tributary_links={joins} seams={seams}")
        return rows

    def test(self):
        yield from self.ready()
        m = self.manager
        m.clear_hydrology_cache()
        a = self.request(0,False)
        yield from self.wait_grid(a)
        rows = yield from self.sections(a)
        a.cancel_grid()
        m.clear_hydrology_cache()
        x,y = self.cfg["road_probe"]
        before = self.loaded(x,y)
        self.add(["road"])
        yield from self.ready()
        assert abs(self.loaded(x,y)-before)>self.cfg["height_tolerance_cm"]
        again = self.request(0,False)
        yield from self.wait_grid(again)
        assert rows==(yield from self.sections(again))
        again.cancel_grid()
        self.clear()
        yield from self.ready()
        assert abs(self.loaded(x,y)-before)<self.cfg["height_tolerance_cm"]
        u.log("HY08 cold repeat and road independence passed")


if __name__ == "__main__":
    run = PathsRun(json.loads((folder/"TM_12.json").read_text(encoding="utf-8")), "test")
    run.start_run()
