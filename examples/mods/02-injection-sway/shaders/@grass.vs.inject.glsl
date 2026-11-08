// bine mod injection example (docs/mods/injections.md).
// @grass resolves to render.grass_vs in profiles/bloodborne.toml. clip is the final clip-space
// position; params[0] is the vec4 from [shader_inject]; time is seconds since the port started.
vec4 p = clip;
float phase = time * params[0].w + p.x * params[0].z;
p.x += sin(phase) * params[0].x * p.w;
p.y += cos(phase * 0.7) * params[0].y * p.w;
clip = p;
