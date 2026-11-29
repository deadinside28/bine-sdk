// SPDX-FileCopyrightText: Copyright 2026 bine contributors
// SPDX-License-Identifier: 0BSD
#version 460

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aTangent;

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

void main() {
    DrawData dd = tbl.d[gl_DrawID];
    vUV = aUV * dd.uvScaleOff.xy + dd.uvScaleOff.zw;
    vNormal = aNormal + aTangent.xyz * 0.001;
    vTint = dd.tint;
    vTexBase = dd.texInfo.x;
    gl_Position = vec4(aPos, 1.0);
}
