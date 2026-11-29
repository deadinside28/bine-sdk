// SPDX-FileCopyrightText: Copyright 2026 bine contributors
// SPDX-License-Identifier: 0BSD
#version 460

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec4 vTint;
layout(location = 3) flat out float vTexBase;

struct DrawData {
    vec4 tint;
    vec4 uvScaleOff;
    vec4 texInfo;
};

layout(set = 0, binding = 1, std430) readonly buffer DrawTable {
    DrawData d[];
} tbl;

// 12 floats per vertex: pos.xyz, normal.xyz, uv.xy, tangent.xyzw.
layout(set = 0, binding = 2, std430) readonly buffer Vertices {
    float v[];
} verts;

void main() {
    int b = gl_VertexIndex * 12;
    vec3 pos = vec3(verts.v[b + 0], verts.v[b + 1], verts.v[b + 2]);
    vec3 nrm = vec3(verts.v[b + 3], verts.v[b + 4], verts.v[b + 5]);
    vec2 uv = vec2(verts.v[b + 6], verts.v[b + 7]);
    vec4 tan = vec4(verts.v[b + 8], verts.v[b + 9], verts.v[b + 10], verts.v[b + 11]);

    DrawData dd = tbl.d[gl_DrawID];
    vUV = uv * dd.uvScaleOff.xy + dd.uvScaleOff.zw;
    vNormal = nrm + tan.xyz * 0.001;
    vTint = dd.tint;
    vTexBase = dd.texInfo.x;
    gl_Position = vec4(pos, 1.0);
}
