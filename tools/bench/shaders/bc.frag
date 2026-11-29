// SPDX-FileCopyrightText: Copyright 2026 bine contributors
// SPDX-License-Identifier: 0BSD
#version 450
#extension GL_EXT_nonuniform_qualifier : require

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec4 vTint;
layout(location = 3) flat in float vTexBase;

layout(set = 0, binding = 0) uniform sampler2D uTex[8];

layout(location = 0) out vec4 oColor;

void main() {
    int b = int(vTexBase + 0.5);
    int i0 = (b + 0) & 7;
    int i1 = (b + 1) & 7;
    int i2 = (b + 2) & 7;
    int i3 = (b + 3) & 7;
    vec4 c = texture(uTex[nonuniformEXT(i0)], vUV)
           + texture(uTex[nonuniformEXT(i1)], vUV * 1.13 + 0.07)
           + texture(uTex[nonuniformEXT(i2)], vUV * 0.87 + 0.11)
           + texture(uTex[nonuniformEXT(i3)], vUV + 0.19);
    oColor = c * 0.25 * vTint + vec4(vNormal * 0.0001, 0.0);
}
