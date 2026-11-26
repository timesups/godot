#pragma once
static const char *environment_receiver_fragment = R"ERSHADER(#version 450
#define RECEIVER_ONLY
layout(location=0) in vec2 uv;
layout(location=2) in vec3 normal;
layout(location=3) in vec4 tangent;
layout(set=1,binding=0) uniform sampler2D normal_map;
layout(set=1,binding=1) uniform sampler2D surface_map;
layout(push_constant) uniform Params { uint control; } pc;
layout(location=0) out vec4 packed_normal;
#ifndef RECEIVER_ONLY
layout(location=1) out vec4 direction;
#endif
void main() {
    vec4 texel = texture(normal_map, uv, -1.0);
    vec2 xy = vec2(texel.a * texel.r, texel.g) * 2.0 - 1.0;
    float z = sqrt(1.0 - clamp(dot(xy, xy), 0.0, 1.0));
    if (!gl_FrontFacing && pc.control != 2u) z = -z;
    if (pc.control == 1u) xy = vec2(0);
    vec3 bitangent = cross(normal, tangent.xyz) * (tangent.w > 0.0 ? 1.0 : -1.0);
    vec3 world = normalize(tangent.xyz * xy.x + bitangent * xy.y + normal * z);
#ifndef RECEIVER_ONLY
    direction = vec4(world, gl_FrontFacing ? 1 : -1);
#endif
    vec3 n = normalize(world);
    vec2 oct = n.xz / dot(vec3(1), abs(n));
    if (n.y <= 0.0)
        oct = (1.0 - abs(oct.yx)) * mix(vec2(-1), vec2(1), greaterThanEqual(oct, vec2(0)));
    packed_normal = vec4(oct * 0.5 + 0.5, texture(surface_map, uv, -1.0).g, 0);
}
)ERSHADER";
