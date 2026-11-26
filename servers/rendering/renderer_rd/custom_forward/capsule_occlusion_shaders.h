#pragma once
static const char *capsule_occlusion_vertex = R"GLSL(#version 450
struct Capsule { vec4 start_radius; vec4 end_length; vec4 axis_weight; };
layout(set=0,binding=0,std140) uniform Parameters {
    layout(row_major) mat4 inverse_view_projection;
    layout(row_major) mat4 relative_view_projection;
    vec4 camera_position;
    vec4 jitter;
    vec4 integration;
    vec4 lut_decode;
    Capsule capsules[128];
} parameters;
layout(location=0) in vec3 position;
layout(location=0) flat out uint capsule_index;
void main() {
    Capsule capsule = parameters.capsules[gl_InstanceIndex];
    vec3 world = ((position * capsule.end_length.w) * parameters.integration.y) +
        ((capsule.start_radius.xyz + capsule.end_length.xyz) * 0.5);
    vec4 clip = vec4(world - parameters.camera_position.xyz, 1.0) * parameters.relative_view_projection;
    vec2 xy = clip.xy - ((parameters.jitter.xy * vec2(2.0, -2.0)) * clip.w);
    gl_Position = vec4(xy.x, -xy.y, clip.zw);
    capsule_index = uint(gl_InstanceIndex);
}
)GLSL";
static const char *capsule_occlusion_fragment = R"GLSL(#version 450
struct Capsule { vec4 start_radius; vec4 end_length; vec4 axis_weight; };
layout(set=0,binding=0,std140) uniform Parameters {
    layout(row_major) mat4 inverse_view_projection;
    layout(row_major) mat4 relative_view_projection;
    vec4 camera_position;
    vec4 jitter;
    vec4 integration;
    vec4 lut_decode;
    Capsule capsules[128];
} parameters;
layout(set=1,binding=0) uniform texture2D depth_texture;
layout(set=1,binding=1) uniform texture2D normal_texture;
layout(set=1,binding=2) uniform texture2D radial_lut;
layout(set=1,binding=3) uniform sampler point_sampler;
layout(set=1,binding=4) uniform sampler linear_sampler;
layout(location=0) flat in uint capsule_index;
layout(location=0) out vec4 coefficients;
// Directional log-SH contribution of a capsule to one world-space receiver.
// The raster pass adds each instance into an RGBA16F coefficient attachment.
vec4 capsule_log_sh(vec3 position, vec3 normal, vec4 start_radius,
                    vec4 end_length, vec4 axis_weight, vec2 integration,
                    texture2D radial_lut, sampler radial_sampler, vec4 lut_decode) {
    float reach = (0.5 * integration.y) * end_length.w;
    float distance_to_center = distance((start_radius.xyz + end_length.xyz) * 0.5, position);
    if (distance_to_center > reach) return vec4(0.0);
    float radius = start_radius.w;
    float spacing = (integration.x * 1.2000000476837158203125) * radius;
    uint samples = min(uint(ceil(end_length.w / spacing)), 8u);
    vec3 step_position = axis_weight.xyz * spacing;
    vec3 center = start_radius.xyz + axis_weight.xyz * (-radius + spacing);
    vec4 total = vec4(0.0);
    for (uint i = 1u; i < samples; i++) {
        vec3 delta = center - position;
        float distance_to_sample = length(delta);
        float height = dot(delta, normal);
        float above = height + radius;
        bool below = height <= 0.0;
        vec4 contribution = vec4(0.0);
        if (!(above <= 0.0 || (distance_to_sample < radius + 9.9999997473787516355514526367188e-06 && below))) {
            float absolute_height = abs(height);
            float effective_radius = radius;
            float effective_distance = distance_to_sample;
            vec3 effective_delta = delta;
            if (absolute_height <= radius) {
                vec3 plane_center = center - normal * height;
                effective_delta = ((center + normal * radius + plane_center) * 0.5) - position;
                float horizon = 1.0;
                if (below) {
                    float circle = sqrt(radius * radius - absolute_height * absolute_height);
                    horizon = min(1.0, (length(position - plane_center) - circle) / circle);
                }
                effective_radius = (0.5 * above) * horizon;
                effective_distance = length(effective_delta);
            }
            vec3 direction = normalize(effective_delta);
            float u = (((sqrt(effective_distance * effective_distance - effective_radius * effective_radius) / effective_distance) * 255.0) + 0.5) * 0.00390625;
            vec2 radial = textureLod(sampler2D(radial_lut, radial_sampler), vec2(u, 0.5), 0.0).zw * lut_decode.xy + lut_decode.zw;
            contribution = radial.xyyy * vec4(0.2820948064327239990234375,
                -0.4886024892330169677734375 * direction.y,
                 0.4886024892330169677734375 * direction.z,
                -0.4886024892330169677734375 * direction.x);
        }
        total += contribution;
        center += step_position;
    }
    return total * ((1.0 - clamp((clamp(distance_to_center / reach, 0.0, 1.0) - 0.300000011920928955078125) * 1.4285714626312255859375, 0.0, 1.0)) * axis_weight.w);
}

void main() {
    vec2 uv = gl_FragCoord.xy * parameters.integration.zw;
    vec2 xy = uv * 2.0 - vec2(1.0);
    vec4 world = vec4(xy.x, -xy.y, textureLod(sampler2D(depth_texture, point_sampler), uv, 0.0).r, 1.0) * parameters.inverse_view_projection;
    vec3 position = world.xyz / vec3(world.w);
    vec2 oct = textureLod(sampler2D(normal_texture, linear_sampler), uv, 0.0).xy * 2.0 - vec2(1.0);
    float y = 1.0 - dot(vec2(1.0), abs(oct));
    vec3 normal = vec3(oct.x, y, oct.y);
    if (y < 0.0) {
        vec2 folded = (vec2(1.0) - abs(normal.zx)) * mix(vec2(-1.0), vec2(1.0), greaterThanEqual(normal.xz, vec2(0.0)));
        normal = vec3(folded.x, normal.y, folded.y);
    }
    normal = normalize(normal);
    Capsule capsule = parameters.capsules[capsule_index];
    coefficients = capsule_log_sh(position, normal, capsule.start_radius, capsule.end_length,
        capsule.axis_weight, parameters.integration.xy, radial_lut, linear_sampler, parameters.lut_decode);
}
)GLSL";
