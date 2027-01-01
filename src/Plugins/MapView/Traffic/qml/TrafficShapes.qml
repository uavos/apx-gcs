/*
 * APX Autopilot project <http://docs.uavos.com>
 *
 * Copyright (c) 2003-2026, Aliaksei Stratsilatau <sa@uavos.com>
 * All rights reserved
 *
 * This file is part of APX Ground Control.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */
import QtQuick

// The bodies the aircraft are drawn with on the 3D map, one for each icon of the flat map
// (see categoryInfo() in TrafficModels.cpp). The 3D map knows nothing of them: they are given
// to it in triangles (ui.map3d.setShape, see Map3DPlugin.qml of the Map3D plugin).
// A shape is a list of parts {points, from, shade}: x to the right, y ahead, z up, about
// 2 units across; from is a point inside the part, shade is how light it is.
QtObject {
    // shapes by the name of the icon
    readonly property var names: ["airplane", "helicopter", "airballoon", "parachute",
                                  "quadcopter", "rocket", "car", "radio-tower"]
    function shape(icon)
    {
        if(icon === "helicopter") return helicopter()
        if(icon === "airballoon") return balloon()
        if(icon === "parachute") return parachute()
        if(icon === "quadcopter") return quadcopter()
        if(icon === "rocket") return rocket()
        if(icon === "car") return car()
        if(icon === "radio-tower") return tower()
        return airplane()
    }
    // the shape an icon is drawn with: an airplane for those that have none of their own
    function name(icon)
    {
        return names.indexOf(icon) >= 0 ? icon : "airplane"
    }

    // ---- parts

    // A body around an axis: rings of n corners, closed with a point at each end.
    // axis "y": along the nose, "z": upright. rings: [place on the axis, radius], the first
    // and the last of radius 0 are the ends
    function lathe(axis, rings, n, shade)
    {
        function at(ring, j)
        {
            var a = 2*Math.PI*j/n + Math.PI/n
            var r = ring[1]
            return axis === "y" ? [r*Math.cos(a), ring[0], r*Math.sin(a)]
                                : [r*Math.cos(a), r*Math.sin(a), ring[0]]
        }
        var pts = []
        for(var i = 0; i + 1 < rings.length; ++i) {
            for(var j = 0; j < n; ++j) {
                var a = at(rings[i], j), b = at(rings[i], j + 1)
                var c = at(rings[i + 1], j + 1), d = at(rings[i + 1], j)
                // at an end the two corners of its ring are one point: one triangle there
                if(rings[i][1] > 0) pts = pts.concat(a, b, c)
                if(rings[i + 1][1] > 0) pts = pts.concat(a, c, d)
            }
        }
        var mid = (rings[0][0] + rings[rings.length - 1][0])/2
        return {points: pts, from: axis === "y" ? [0, mid, 0] : [0, 0, mid], shade: shade}
    }

    // a part put at another place
    function moved(part, d)
    {
        var pts = part.points.slice()
        for(var i = 0; i < pts.length; ++i)
            pts[i] += d[i % 3]
        return {points: pts, from: [part.from[0] + d[0], part.from[1] + d[1], part.from[2] + d[2]], shade: part.shade}
    }

    // a box around a point, of the sizes along x, y and z
    function box(c, sx, sy, sz, shade)
    {
        var x0 = c[0] - sx/2, x1 = c[0] + sx/2
        var y0 = c[1] - sy/2, y1 = c[1] + sy/2
        var z0 = c[2] - sz/2, z1 = c[2] + sz/2
        var p = [[x0,y0,z0],[x1,y0,z0],[x1,y1,z0],[x0,y1,z0],[x0,y0,z1],[x1,y0,z1],[x1,y1,z1],[x0,y1,z1]]
        var q = [[0,1,2,3],[4,5,6,7],[0,1,5,4],[1,2,6,5],[2,3,7,6],[3,0,4,7]]
        var pts = []
        for(var i = 0; i < q.length; ++i)
            pts = pts.concat(p[q[i][0]], p[q[i][1]], p[q[i][2]], p[q[i][0]], p[q[i][2]], p[q[i][3]])
        return {points: pts, from: c, shade: shade}
    }

    // a thin plate of four corners, as thick as told: a wing, a fin, a blade
    function plate(a, b, c, d, thick, shade)
    {
        var u = [b[0]-a[0], b[1]-a[1], b[2]-a[2]], v = [d[0]-a[0], d[1]-a[1], d[2]-a[2]]
        var n = [u[1]*v[2]-u[2]*v[1], u[2]*v[0]-u[0]*v[2], u[0]*v[1]-u[1]*v[0]]
        var l = Math.sqrt(n[0]*n[0] + n[1]*n[1] + n[2]*n[2]) || 1
        var h = thick/2/l
        function off(p, k){ return [p[0] + n[0]*h*k, p[1] + n[1]*h*k, p[2] + n[2]*h*k] }
        var lo = [off(a,-1), off(b,-1), off(c,-1), off(d,-1)]
        var hi = [off(a,1), off(b,1), off(c,1), off(d,1)]
        var pts = [].concat(lo[0], lo[1], lo[2], lo[0], lo[2], lo[3],
                            hi[0], hi[1], hi[2], hi[0], hi[2], hi[3])
        for(var i = 0; i < 4; ++i) {
            var j = (i + 1) % 4
            pts = pts.concat(lo[i], lo[j], hi[j], lo[i], hi[j], hi[i])
        }
        return {points: pts,
                from: [(a[0]+b[0]+c[0]+d[0])/4, (a[1]+b[1]+c[1]+d[1])/4, (a[2]+b[2]+c[2]+d[2])/4],
                shade: shade}
    }

    // ---- shapes

    function airplane()
    {
        var parts = [
            // nose, body and tail
            lathe("y", [[1.15, 0], [0.62, 0.15]], 6, 0.35),
            lathe("y", [[0.62, 0.15], [-0.25, 0.15], [-1.05, 0]], 6, 0.92),
            // fin
            plate([0, -0.62, 0.08], [0, -1.04, 0.08], [0, -1.08, 0.5], [0, -0.92, 0.5], 0.03, 0.6)
        ]
        for(var s = -1; s <= 1; s += 2) {
            parts.push(plate([s*0.10, 0.42, 0.03], [s*0.10, -0.12, 0.03], [s*0.85, -0.10, 0.08], [s*0.85, 0.22, 0.08], 0.03, 1))
            parts.push(plate([s*0.85, 0.22, 0.08], [s*0.85, -0.10, 0.08], [s*1.10, -0.09, 0.10], [s*1.10, 0.13, 0.10], 0.03, 0.6))
            parts.push(plate([s*0.04, -0.72, 0.06], [s*0.04, -1.02, 0.06], [s*0.42, -1.02, 0.06], [s*0.42, -0.88, 0.06], 0.03, 1))
        }
        return parts
    }

    function helicopter()
    {
        var parts = [
            // cabin with a dark nose, the boom behind it
            lathe("y", [[0.80, 0], [0.50, 0.26]], 6, 0.35),
            lathe("y", [[0.50, 0.26], [-0.05, 0.30], [-0.40, 0.10]], 6, 0.92),
            box([0, -0.80, 0.08], 0.09, 0.85, 0.09, 0.92),
            // fin and the small rotor on it
            plate([0, -1.05, 0.05], [0, -1.25, 0.05], [0, -1.32, 0.45], [0, -1.18, 0.45], 0.03, 0.6),
            plate([0.05, -1.22, 0.10], [0.05, -1.22, 0.40], [0.05, -1.16, 0.40], [0.05, -1.16, 0.10], 0.02, 0.35),
            // mast and the rotor: two blades across
            box([0, 0.10, 0.36], 0.08, 0.08, 0.16, 0.35),
            plate([-1.10, 0.04, 0.45], [1.10, 0.04, 0.45], [1.10, 0.16, 0.45], [-1.10, 0.16, 0.45], 0.02, 0.6),
            plate([-0.06, -1.00, 0.45], [0.06, -1.00, 0.45], [0.06, 1.20, 0.45], [-0.06, 1.20, 0.45], 0.02, 0.6)
        ]
        // skids
        for(var s = -1; s <= 1; s += 2) {
            parts.push(box([s*0.24, 0.15, -0.40], 0.04, 0.90, 0.04, 0.35))
            parts.push(box([s*0.22, 0.40, -0.32], 0.03, 0.03, 0.16, 0.35))
            parts.push(box([s*0.22, -0.10, -0.32], 0.03, 0.03, 0.16, 0.35))
        }
        return parts
    }

    function balloon()
    {
        return [
            // the envelope with a lighter band around, the basket under it
            lathe("z", [[-0.45, 0.10], [-0.05, 0.55], [0.35, 0.82]], 8, 0.92),
            lathe("z", [[0.35, 0.82], [0.60, 0.86]], 8, 0.6),
            lathe("z", [[0.60, 0.86], [0.95, 0.70], [1.20, 0.38], [1.30, 0]], 8, 0.92),
            lathe("z", [[-0.45, 0.10], [-0.47, 0]], 8, 0.35),
            box([0, 0, -0.85], 0.24, 0.24, 0.22, 0.35)
        ]
    }

    function parachute()
    {
        var parts = [
            // the canopy, the one under it
            lathe("z", [[0.45, 0], [0.50, 0.95], [0.82, 0.78], [1.02, 0.45], [1.10, 0]], 8, 0.92),
            box([0, 0, -0.80], 0.18, 0.14, 0.46, 0.35)
        ]
        // the lines
        for(var sx = -1; sx <= 1; sx += 2) {
            for(var sy = -1; sy <= 1; sy += 2)
                parts.push(plate([sx*0.64, sy*0.64, 0.50], [sx*0.67, sy*0.61, 0.50],
                                 [sx*0.05, sy*0.02, -0.58], [sx*0.02, sy*0.05, -0.58], 0.02, 0.6))
        }
        return parts
    }

    function quadcopter()
    {
        var parts = [
            box([0, 0, 0], 0.46, 0.56, 0.16, 0.92),
            box([0, 0.26, 0.02], 0.30, 0.10, 0.12, 0.35), // the front is dark
            // arms across
            plate([-0.80, -0.72, 0.02], [-0.72, -0.80, 0.02], [0.80, 0.72, 0.02], [0.72, 0.80, 0.02], 0.05, 0.6),
            plate([0.80, -0.72, 0.02], [0.72, -0.80, 0.02], [-0.80, 0.72, 0.02], [-0.72, 0.80, 0.02], 0.05, 0.6)
        ]
        // rotors at their ends, legs under the body
        var rotor = lathe("z", [[0.09, 0], [0.10, 0.40], [0.12, 0.40], [0.13, 0]], 8, 1)
        for(var sx = -1; sx <= 1; sx += 2) {
            for(var sy = -1; sy <= 1; sy += 2)
                parts.push(moved(rotor, [sx*0.76, sy*0.76, 0]))
            parts.push(box([sx*0.20, 0, -0.18], 0.04, 0.50, 0.04, 0.35))
        }
        return parts
    }

    function rocket()
    {
        var parts = [
            lathe("y", [[1.30, 0], [0.70, 0.20]], 8, 0.35),
            lathe("y", [[0.70, 0.20], [-0.95, 0.20], [-1.05, 0.12], [-1.06, 0]], 8, 0.92)
        ]
        // fins: to the sides, up and down
        for(var s = -1; s <= 1; s += 2) {
            parts.push(plate([s*0.18, -0.50, 0], [s*0.18, -1.00, 0], [s*0.55, -1.12, 0], [s*0.55, -0.86, 0], 0.03, 0.6))
            parts.push(plate([0, -0.50, s*0.18], [0, -1.00, s*0.18], [0, -1.12, s*0.55], [0, -0.86, s*0.55], 0.03, 0.6))
        }
        return parts
    }

    // a vehicle on the ground, its wheels at the place
    function car()
    {
        var parts = [
            box([0, 0, 0.30], 0.90, 1.90, 0.32, 0.92),
            box([0, -0.12, 0.60], 0.80, 1.00, 0.28, 0.35), // windows around
            box([0, -0.12, 0.75], 0.78, 0.90, 0.03, 0.92), // roof
            box([0, -0.12, 0.81], 0.50, 0.12, 0.08, 1)     // the light bar
        ]
        for(var sx = -1; sx <= 1; sx += 2) {
            for(var sy = -1; sy <= 1; sy += 2)
                parts.push(box([sx*0.44, sy*0.60, 0.16], 0.12, 0.34, 0.32, 0.35))
        }
        return parts
    }

    // an obstacle: a mast on the ground, its foot at the place
    function tower()
    {
        return [
            lathe("z", [[0, 0.32], [0.70, 0.20]], 4, 0.92),
            lathe("z", [[0.70, 0.20], [1.40, 0.10]], 4, 0.6),
            lathe("z", [[1.40, 0.10], [2.00, 0.04], [2.05, 0]], 4, 0.92),
            lathe("z", [[0, 0.32], [-0.01, 0]], 4, 0.35),
            box([0, 0, 2.10], 0.14, 0.14, 0.14, 1)
        ]
    }
}
