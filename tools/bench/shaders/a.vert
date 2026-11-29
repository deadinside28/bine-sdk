// SPDX-FileCopyrightText: Copyright 2026 bine contributors
// SPDX-License-Identifier: 0BSD
#version 450

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aTangent;

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec4 vTint;

layout(set = 0, binding = 8) uniform DrawUBO {
    vec4 tint;
    vec4 uvScaleOff;
} ubo;

void main() {
    vUV = aUV * ubo.uvScaleOff.xy + ubo.uvScaleOff.zw;
    vNormal = aNormal + aTangent.xyz * 0.001;
    vTint = ubo.tint;
    gl_Position = vec4(aPos, 1.0);
}
