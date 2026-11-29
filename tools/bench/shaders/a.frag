// SPDX-FileCopyrightText: Copyright 2026 bine contributors
// SPDX-License-Identifier: 0BSD
#version 450

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec4 vTint;

layout(set = 0, binding = 0) uniform sampler2D uT0;
layout(set = 0, binding = 1) uniform sampler2D uT1;
layout(set = 0, binding = 2) uniform sampler2D uT2;
layout(set = 0, binding = 3) uniform sampler2D uT3;

layout(location = 0) out vec4 oColor;

void main() {
    vec4 c = texture(uT0, vUV)
           + texture(uT1, vUV * 1.13 + 0.07)
           + texture(uT2, vUV * 0.87 + 0.11)
           + texture(uT3, vUV + 0.19);
    oColor = c * 0.25 * vTint + vec4(vNormal * 0.0001, 0.0);
}
