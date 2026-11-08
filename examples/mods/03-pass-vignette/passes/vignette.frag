// bine mod pass example (docs/mods/passes.md). The source is the finished frame after the
// game's UI and the port's display encoding; uv is 0..1 over it. params[0].x is the vignette
// strength, .y the inner radius and .z the outer radius.
#version 450

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;

layout(binding = 0) uniform sampler2D source;

layout(push_constant) uniform Pass {
    vec4 params[4];
    vec4 size_time;
} pc;

void main() {
    vec4 src = texture(source, uv);
    float aspect = pc.size_time.x / max(pc.size_time.y, 1.0);
    vec2 p = (uv - 0.5) * 2.0;
    p.x *= aspect;
    float radius = length(p) / length(vec2(aspect, 1.0));
    float vignette = smoothstep(pc.params[0].y, max(pc.params[0].z, pc.params[0].y + 0.001), radius);
    vec3 rgb = src.rgb * (1.0 - pc.params[0].x * vignette);
    color = vec4(clamp(rgb, 0.0, 1.0), src.a);
}
