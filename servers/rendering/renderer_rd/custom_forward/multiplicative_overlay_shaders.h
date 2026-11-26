#pragma once
static const char *overlay_vertex = R"GLSL(#version 450
layout(set=0,binding=0,std140) uniform Camera { mat4 clip_change; } camera;
layout(location=0) in vec4 reference_clip;
layout(location=1) in vec3 position;
layout(location=2) in vec3 normal;
layout(location=3) in vec2 uv;
layout(location=0) out vec2 surface_uv;
layout(location=1) out vec3 world_position;
layout(location=2) out vec3 world_normal;
void main() {
    gl_Position = camera.clip_change * reference_clip;
    surface_uv = uv; world_position = position; world_normal = normal;
}
)GLSL";
static const char *overlay_decal_fragment = R"GLSL(#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(set=0,binding=1,std140) uniform Material {
    vec4 tint;
    vec4 secondary_tint;
    vec4 options; // red-as-alpha, tint weight, mip bias, coverage light count
    vec4 coverage_lights[18]; // position/radius, direction/cone, strength/shape
} material;
layout(set=1,binding=0) uniform texture2D color_texture;
layout(set=1,binding=1) uniform texture2D normal_texture;
layout(set=1,binding=2) uniform sampler color_sampler;
layout(location=0) in vec2 surface_uv;
layout(location=1) in vec3 world_position;
layout(location=2) in vec3 world_normal;
layout(location=0) out vec4 multiplier;
layout(location=1) out vec4 unused_motion;
// Coverage lights alter decal opacity, independently of surface illumination.
// This specialization supports unboxed spot coverage lights. Asset conversion
// must reject unsupported shapes, rather than silently dropping their effect.
float overlay_coverage_light(vec3 world_position, vec4 position_radius,
                             vec4 packed_direction_cone, vec4 coverage_shape) {
    float a = (0.5 + 0.5 * packed_direction_cone.y) - abs(packed_direction_cone.x);
    float b = packed_direction_cone.y - a;
    float c = abs(max((1.0 - abs(a)) - abs(b), 0.00048828125));
    vec3 axis = normalize(vec3(a, b, packed_direction_cone.x >= 0.0 ? c : -c));
    vec3 delta = position_radius.xyz - world_position;
    vec3 negative_axis = -axis;
    delta = mix(delta, negative_axis * dot(delta, negative_axis), vec3(float(coverage_shape.z > 0.5)));
    float distance_squared = dot(delta, delta);
    vec3 direction = delta * inversesqrt(distance_squared);
    float exponent = max(2.0 * coverage_shape.y, 0.100000001490116119384765625);
    vec3 scaled_delta = delta * position_radius.w;
    float radial = pow(1.0 - clamp(dot(scaled_delta, scaled_delta), 0.0, 1.0), exponent);
    float cone = clamp((dot(direction, negative_axis) - packed_direction_cone.z) * packed_direction_cone.w, 0.0, 1.0);
    float attenuation = radial * (cone * cone);
    return attenuation > 9.9999997473787516355514526367188e-05 ? attenuation * coverage_shape.x : 0.0;
}

vec4 overlay_surface_sample(vec4 sampled, float red_as_alpha, vec4 tint,
                            float coverage_light, bool excluded_receiver) {
    vec4 surface = mix(sampled, vec4(1.0, 1.0, 1.0, sampled.x), vec4(red_as_alpha)) * tint;
    surface.a = excluded_receiver ? 0.0 : surface.a * (1.0 - coverage_light);
    return surface;
}

// Linear-HDR destination multiplier. The renderer uses Zero / SrcColor,
// preserves motion and depth, and applies the material's stencil predicate.
// Coverage already contains texture alpha, receiver exclusion, light and fog.
vec3 overlay_tint_multiplier(vec3 sampled_tint, float coverage, float opacity,
                            float tint_weight, vec4 secondary_tint) {
    vec3 tint = mix(sampled_tint, secondary_tint.rgb,
                    vec3(tint_weight * secondary_tint.a));
    float amount = (coverage * opacity) *
        ((1.0 - tint_weight) + ((1.0 - secondary_tint.a) * tint_weight));
    return mix(vec3(1.0), tint, vec3(amount));
}

// Shadow tint and capsule directional occlusion are separate inputs.
// capsule_visibility is reconstructed from directional coefficients upstream;
// it is neither the character shadow atlas nor face SDF.
vec3 overlay_occlusion_multiplier(float shadow_amount, vec3 shadow_tint,
                                 float capsule_visibility, vec3 capsule_tint) {
    return mix(mix(vec3(1.0), shadow_tint, vec3(shadow_amount)),
               capsule_tint, vec3(1.0) - vec3(capsule_visibility));
}

// Exponentiate first-order log-SH capsule coefficients using range reduction.
// The LUT returns the two radial terms; repeated SH products undo the scaling.
mat4 overlay_sh_product(vec4 sh) {
    return mat4(sh, vec4(sh.yx, 0.0, 0.0),
                vec4(sh.z, 0.0, sh.x, 0.0),
                vec4(sh.w, 0.0, 0.0, sh.x)) * 0.282094776630401611328125;
}

vec4 overlay_capsule_sh(vec4 coefficients, texture2D radial_lut, sampler radial_sampler,
                       vec4 lut_range, vec2 lut_domain) {
    if (!any(greaterThan(abs(coefficients), vec4(9.9999997473787516355514526367188e-05))))
        return vec4(0.0, 0.0, 0.0, 1.0);
    float magnitude = length(coefficients.yzw);
    uint squares = 0u;
    float reduction = 1.0;
    while (magnitude > 4.599999904632568359375) {
        squares++;
        reduction *= 0.5;
        magnitude *= 0.5;
    }
    vec4 reduced = coefficients * reduction;
    vec4 direction = vec4(0.0, reduced.yzw);
    float u = ((((length(direction) * lut_domain.x) + lut_domain.y) * 255.0) + 0.5) * 0.00390625;
    vec2 radial = textureLod(sampler2D(radial_lut, radial_sampler), vec2(u, 0.5), 0.0).xy * lut_range.xy + lut_range.zw;
    vec4 sh = vec4(radial.x * 3.5449078083038330078125, direction.yzw * radial.y) *
              exp(reduced.x * 0.282094776630401611328125);
    for (uint i = 0u; i < squares; i++) sh *= overlay_sh_product(sh);
    vec4 projected = vec4(1.1283791065216064453125, -0.0, 0.0, -0.0) * overlay_sh_product(sh);
    return vec4(projected.x * 0.886226952075958251953125,
                projected.w * -1.02332675457000732421875,
                projected.y * -1.02332675457000732421875,
                projected.z * 1.02332675457000732421875).yzwx;
}

void main() {
    float coverage=0.0;
    for(int i=0;i<int(material.options.w);i++)coverage=clamp(coverage+overlay_coverage_light(world_position,
        material.coverage_lights[i*3],material.coverage_lights[i*3+1],material.coverage_lights[i*3+2]),0.0,1.0);
    bool excluded=false;
#ifdef EXCLUDE_NORMAL_ALPHA
    excluded=texelFetch(normal_texture,ivec2(gl_FragCoord.xy),0).w==1.0;
#endif
    vec4 surface=overlay_surface_sample(texture(sampler2D(color_texture,color_sampler),surface_uv,material.options.z),
        material.options.x,material.tint,coverage,excluded);
    multiplier=vec4(overlay_tint_multiplier(surface.rgb,surface.a,material.tint.a,material.options.y,material.secondary_tint),surface.a);
    unused_motion=vec4(0.0);
}
)GLSL";
static const char *overlay_decal_excluding_fragment = R"GLSL(#version 450
#define EXCLUDE_NORMAL_ALPHA
#extension GL_EXT_samplerless_texture_functions : require
layout(set=0,binding=1,std140) uniform Material {
    vec4 tint;
    vec4 secondary_tint;
    vec4 options; // red-as-alpha, tint weight, mip bias, coverage light count
    vec4 coverage_lights[18]; // position/radius, direction/cone, strength/shape
} material;
layout(set=1,binding=0) uniform texture2D color_texture;
layout(set=1,binding=1) uniform texture2D normal_texture;
layout(set=1,binding=2) uniform sampler color_sampler;
layout(location=0) in vec2 surface_uv;
layout(location=1) in vec3 world_position;
layout(location=2) in vec3 world_normal;
layout(location=0) out vec4 multiplier;
layout(location=1) out vec4 unused_motion;
// Coverage lights alter decal opacity, independently of surface illumination.
// This specialization supports unboxed spot coverage lights. Asset conversion
// must reject unsupported shapes, rather than silently dropping their effect.
float overlay_coverage_light(vec3 world_position, vec4 position_radius,
                             vec4 packed_direction_cone, vec4 coverage_shape) {
    float a = (0.5 + 0.5 * packed_direction_cone.y) - abs(packed_direction_cone.x);
    float b = packed_direction_cone.y - a;
    float c = abs(max((1.0 - abs(a)) - abs(b), 0.00048828125));
    vec3 axis = normalize(vec3(a, b, packed_direction_cone.x >= 0.0 ? c : -c));
    vec3 delta = position_radius.xyz - world_position;
    vec3 negative_axis = -axis;
    delta = mix(delta, negative_axis * dot(delta, negative_axis), vec3(float(coverage_shape.z > 0.5)));
    float distance_squared = dot(delta, delta);
    vec3 direction = delta * inversesqrt(distance_squared);
    float exponent = max(2.0 * coverage_shape.y, 0.100000001490116119384765625);
    vec3 scaled_delta = delta * position_radius.w;
    float radial = pow(1.0 - clamp(dot(scaled_delta, scaled_delta), 0.0, 1.0), exponent);
    float cone = clamp((dot(direction, negative_axis) - packed_direction_cone.z) * packed_direction_cone.w, 0.0, 1.0);
    float attenuation = radial * (cone * cone);
    return attenuation > 9.9999997473787516355514526367188e-05 ? attenuation * coverage_shape.x : 0.0;
}

vec4 overlay_surface_sample(vec4 sampled, float red_as_alpha, vec4 tint,
                            float coverage_light, bool excluded_receiver) {
    vec4 surface = mix(sampled, vec4(1.0, 1.0, 1.0, sampled.x), vec4(red_as_alpha)) * tint;
    surface.a = excluded_receiver ? 0.0 : surface.a * (1.0 - coverage_light);
    return surface;
}

// Linear-HDR destination multiplier. The renderer uses Zero / SrcColor,
// preserves motion and depth, and applies the material's stencil predicate.
// Coverage already contains texture alpha, receiver exclusion, light and fog.
vec3 overlay_tint_multiplier(vec3 sampled_tint, float coverage, float opacity,
                            float tint_weight, vec4 secondary_tint) {
    vec3 tint = mix(sampled_tint, secondary_tint.rgb,
                    vec3(tint_weight * secondary_tint.a));
    float amount = (coverage * opacity) *
        ((1.0 - tint_weight) + ((1.0 - secondary_tint.a) * tint_weight));
    return mix(vec3(1.0), tint, vec3(amount));
}

// Shadow tint and capsule directional occlusion are separate inputs.
// capsule_visibility is reconstructed from directional coefficients upstream;
// it is neither the character shadow atlas nor face SDF.
vec3 overlay_occlusion_multiplier(float shadow_amount, vec3 shadow_tint,
                                 float capsule_visibility, vec3 capsule_tint) {
    return mix(mix(vec3(1.0), shadow_tint, vec3(shadow_amount)),
               capsule_tint, vec3(1.0) - vec3(capsule_visibility));
}

// Exponentiate first-order log-SH capsule coefficients using range reduction.
// The LUT returns the two radial terms; repeated SH products undo the scaling.
mat4 overlay_sh_product(vec4 sh) {
    return mat4(sh, vec4(sh.yx, 0.0, 0.0),
                vec4(sh.z, 0.0, sh.x, 0.0),
                vec4(sh.w, 0.0, 0.0, sh.x)) * 0.282094776630401611328125;
}

vec4 overlay_capsule_sh(vec4 coefficients, texture2D radial_lut, sampler radial_sampler,
                       vec4 lut_range, vec2 lut_domain) {
    if (!any(greaterThan(abs(coefficients), vec4(9.9999997473787516355514526367188e-05))))
        return vec4(0.0, 0.0, 0.0, 1.0);
    float magnitude = length(coefficients.yzw);
    uint squares = 0u;
    float reduction = 1.0;
    while (magnitude > 4.599999904632568359375) {
        squares++;
        reduction *= 0.5;
        magnitude *= 0.5;
    }
    vec4 reduced = coefficients * reduction;
    vec4 direction = vec4(0.0, reduced.yzw);
    float u = ((((length(direction) * lut_domain.x) + lut_domain.y) * 255.0) + 0.5) * 0.00390625;
    vec2 radial = textureLod(sampler2D(radial_lut, radial_sampler), vec2(u, 0.5), 0.0).xy * lut_range.xy + lut_range.zw;
    vec4 sh = vec4(radial.x * 3.5449078083038330078125, direction.yzw * radial.y) *
              exp(reduced.x * 0.282094776630401611328125);
    for (uint i = 0u; i < squares; i++) sh *= overlay_sh_product(sh);
    vec4 projected = vec4(1.1283791065216064453125, -0.0, 0.0, -0.0) * overlay_sh_product(sh);
    return vec4(projected.x * 0.886226952075958251953125,
                projected.w * -1.02332675457000732421875,
                projected.y * -1.02332675457000732421875,
                projected.z * 1.02332675457000732421875).yzwx;
}

void main() {
    float coverage=0.0;
    for(int i=0;i<int(material.options.w);i++)coverage=clamp(coverage+overlay_coverage_light(world_position,
        material.coverage_lights[i*3],material.coverage_lights[i*3+1],material.coverage_lights[i*3+2]),0.0,1.0);
    bool excluded=false;
#ifdef EXCLUDE_NORMAL_ALPHA
    excluded=texelFetch(normal_texture,ivec2(gl_FragCoord.xy),0).w==1.0;
#endif
    vec4 surface=overlay_surface_sample(texture(sampler2D(color_texture,color_sampler),surface_uv,material.options.z),
        material.options.x,material.tint,coverage,excluded);
    multiplier=vec4(overlay_tint_multiplier(surface.rgb,surface.a,material.tint.a,material.options.y,material.secondary_tint),surface.a);
    unused_motion=vec4(0.0);
}
)GLSL";
static const char *overlay_occlusion_fragment = R"GLSL(#version 450
struct ShadowReceiver { mat4 transform; vec4 bias; vec4 direction; vec4 rect; uvec4 flags; };
layout(set=0,binding=1,std140) uniform Material {
    vec4 shadow_tint;
    vec4 capsule_tint;
    vec4 fade; // enabled, start, width, reserved
    vec4 origin;
    vec4 mixing; // strength, ignore-atlas, ignore-global, global visibility
    vec4 screen;
    vec4 lut_range;
    vec4 lut_domain;
    vec4 atlas_texel;
    uvec4 layers; // receiver layer mask, shadow count
    layout(row_major) ShadowReceiver shadows[15];
} material;
layout(set=1,binding=0) uniform texture2D shadow_atlas;
layout(set=1,binding=1) uniform texture2D capsule_texture;
layout(set=1,binding=2) uniform texture2D radial_lut;
layout(set=1,binding=3) uniform samplerShadow comparison_sampler;
layout(set=1,binding=4) uniform sampler linear_sampler;
layout(location=0) in vec2 surface_uv;
layout(location=1) in vec3 world_position;
layout(location=2) in vec3 world_normal;
layout(location=0) out vec4 multiplier;
layout(location=1) out vec4 unused_motion;
void overlay_tent_axis(float delta, out vec3 weights, out vec3 offsets) {
    float shifted = delta + 0.5;
    float square = shifted * shifted;
    float left = 1.0 - delta;
    float negative = min(delta, 0.0);
    float right = delta + 1.0;
    float positive = max(delta, 0.0);
    vec3 upper = vec3(0.16 * left, 0.16 * ((right - positive * positive) + 1.0), square * 0.08);
    vec3 lower = vec3(0.16 * (square * 0.5 - delta), 0.16 * ((left - negative * negative) + 1.0), 0.16 * right);
    weights = lower + upper;
    offsets = upper / weights + vec3(-2.5, -0.5, 1.5);
}
float overlay_shadow_visibility(texture2D atlas, samplerShadow comparison,
        vec3 world, vec3 normal, vec3 direction, mat4 transform,
        vec2 bias, vec4 rect, vec4 texel) {
    float slope = 1.0 - clamp(dot(normal, direction), 0.0, 0.89999997615814208984375);
    vec4 projected = vec4((world - direction * (slope * bias.x)) + normal * (slope * bias.y), 1.0) * transform;
    projected.z = max(projected.z, 0.00999999977648258209228515625);
    if (any(lessThanEqual(projected.xyz, vec3(0.0))) || any(greaterThanEqual(projected.xyz, vec3(1.0))) || isnan(projected.z)) return 1.0;
    vec2 pixel = (rect.xy + projected.xy * rect.zw) * texel.zw;
    vec2 center = floor(pixel + vec2(0.5));
    vec3 wx, wy, ox, oy;
    overlay_tent_axis(pixel.x - center.x, wx, ox);
    overlay_tent_axis(pixel.y - center.y, wy, oy);
    ox *= texel.x; oy *= texel.y;
    vec2 uv = center * texel.xy;
    float result = 0.0;
    for (int y = 0; y < 3; y++) for (int x = 0; x < 3; x++)
        result += (wx[x] * wy[y]) * textureLod(sampler2DShadow(atlas, comparison), vec3(uv + vec2(ox[x], oy[y]), projected.z), 0.0);
    return result;
}

// Linear-HDR destination multiplier. The renderer uses Zero / SrcColor,
// preserves motion and depth, and applies the material's stencil predicate.
// Coverage already contains texture alpha, receiver exclusion, light and fog.
vec3 overlay_tint_multiplier(vec3 sampled_tint, float coverage, float opacity,
                            float tint_weight, vec4 secondary_tint) {
    vec3 tint = mix(sampled_tint, secondary_tint.rgb,
                    vec3(tint_weight * secondary_tint.a));
    float amount = (coverage * opacity) *
        ((1.0 - tint_weight) + ((1.0 - secondary_tint.a) * tint_weight));
    return mix(vec3(1.0), tint, vec3(amount));
}

// Shadow tint and capsule directional occlusion are separate inputs.
// capsule_visibility is reconstructed from directional coefficients upstream;
// it is neither the character shadow atlas nor face SDF.
vec3 overlay_occlusion_multiplier(float shadow_amount, vec3 shadow_tint,
                                 float capsule_visibility, vec3 capsule_tint) {
    return mix(mix(vec3(1.0), shadow_tint, vec3(shadow_amount)),
               capsule_tint, vec3(1.0) - vec3(capsule_visibility));
}

// Exponentiate first-order log-SH capsule coefficients using range reduction.
// The LUT returns the two radial terms; repeated SH products undo the scaling.
mat4 overlay_sh_product(vec4 sh) {
    return mat4(sh, vec4(sh.yx, 0.0, 0.0),
                vec4(sh.z, 0.0, sh.x, 0.0),
                vec4(sh.w, 0.0, 0.0, sh.x)) * 0.282094776630401611328125;
}

vec4 overlay_capsule_sh(vec4 coefficients, texture2D radial_lut, sampler radial_sampler,
                       vec4 lut_range, vec2 lut_domain) {
    if (!any(greaterThan(abs(coefficients), vec4(9.9999997473787516355514526367188e-05))))
        return vec4(0.0, 0.0, 0.0, 1.0);
    float magnitude = length(coefficients.yzw);
    uint squares = 0u;
    float reduction = 1.0;
    while (magnitude > 4.599999904632568359375) {
        squares++;
        reduction *= 0.5;
        magnitude *= 0.5;
    }
    vec4 reduced = coefficients * reduction;
    vec4 direction = vec4(0.0, reduced.yzw);
    float u = ((((length(direction) * lut_domain.x) + lut_domain.y) * 255.0) + 0.5) * 0.00390625;
    vec2 radial = textureLod(sampler2D(radial_lut, radial_sampler), vec2(u, 0.5), 0.0).xy * lut_range.xy + lut_range.zw;
    vec4 sh = vec4(radial.x * 3.5449078083038330078125, direction.yzw * radial.y) *
              exp(reduced.x * 0.282094776630401611328125);
    for (uint i = 0u; i < squares; i++) sh *= overlay_sh_product(sh);
    vec4 projected = vec4(1.1283791065216064453125, -0.0, 0.0, -0.0) * overlay_sh_product(sh);
    return vec4(projected.x * 0.886226952075958251953125,
                projected.w * -1.02332675457000732421875,
                projected.y * -1.02332675457000732421875,
                projected.z * 1.02332675457000732421875).yzwx;
}

void main() {
    float visibility=1.0;
    for(uint i=0u;i<material.layers.y;i++) {
        if((material.layers.x&material.shadows[i].flags.x)==0u)continue;
        visibility=min(visibility,overlay_shadow_visibility(shadow_atlas,comparison_sampler,world_position,world_normal,
            material.shadows[i].direction.xyz,material.shadows[i].transform,material.shadows[i].bias.xy,material.shadows[i].rect,material.atlas_texel));
    }
    float shadow=clamp(0.949999988079071044921875-min(
        mix(mix(1.0,visibility,material.mixing.x),1.0,material.mixing.y),
        mix(mix(1.0,material.mixing.w,material.mixing.x),1.0,material.mixing.z)),0.0,1.0)*material.shadow_tint.a;
    if(material.fade.x>0.5)shadow*=smoothstep(material.fade.y+material.fade.z,material.fade.y,distance(world_position,material.origin.xyz));
    vec4 sh=overlay_capsule_sh(textureLod(sampler2D(capsule_texture,linear_sampler),gl_FragCoord.xy*material.screen.xy,0.0),radial_lut,linear_sampler,material.lut_range,material.lut_domain.xy);
    float visibility_capsule=clamp(dot(vec3(max(0.0,dot(sh,vec4(0.0,1.0,0.0,1.0)))),vec3(0.21267290413379669189453125,0.715152204036712646484375,0.072175003588199615478515625)),0.0,1.0);
    multiplier=vec4(overlay_occlusion_multiplier(shadow,material.shadow_tint.rgb,visibility_capsule,material.capsule_tint.rgb),1.0);
    unused_motion=vec4(0.0);
}
)GLSL";
