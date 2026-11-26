#pragma once

static const char *environment_geometry_vertex = R"GLSL(#version 450
invariant gl_Position;
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 tangent;
layout(location=4) in vec2 uv0;
layout(location=5) in vec2 uv1;
layout(set=0,binding=0,std140) uniform Geometry {
    layout(row_major) mat4 model;
    layout(row_major) mat4 previous_model;
    layout(row_major) mat4 view_projection;
    layout(row_major) mat4 previous_view_projection;
    vec4 camera_origin;
    vec4 previous_origin;
    vec4 jitter;
    vec4 instance; // tangent orientation, previous model enable, previous position enable
} g;
layout(location=0) out vec2 surface_uv;
layout(location=1) out vec2 secondary_uv;
layout(location=2) out vec3 world_normal;
layout(location=3) out vec4 world_tangent;
layout(location=5) out vec3 current_clip;
layout(location=6) out vec3 previous_clip;
void main() {
    mat3 basis = mat3(g.model[0].xyz,g.model[1].xyz,g.model[2].xyz);
    vec3 translation = vec3(g.model[0].w,g.model[1].w,g.model[2].w);
    vec3 relative = position * basis + (translation - g.camera_origin.xyz);
    vec3 transformed_normal = (vec3(1.0/dot(basis[0],basis[0]),
        1.0/dot(basis[1],basis[1]),1.0/dot(basis[2],basis[2])) * normal) * basis;
    vec3 transformed_tangent = tangent.xyz * basis;
    vec4 clip = vec4(relative,1.0) * g.view_projection;
    vec2 jittered = clip.xy - ((g.jitter.zw * vec2(2.0,-2.0)) * clip.w);
    gl_Position = vec4(jittered.x,-jittered.y,clip.zw);
    surface_uv = uv0;
    secondary_uv = uv1;
    world_normal = transformed_normal * inversesqrt(max(1.1754943508222875e-38,dot(transformed_normal,transformed_normal)));
    world_tangent = vec4(transformed_tangent * inversesqrt(max(1.1754943508222875e-38,dot(transformed_tangent,transformed_tangent))),
                         tangent.w * (g.instance.x >= 0.0 ? 1.0 : -1.0));
    current_clip = clip.xyw;
    vec3 previous_relative = position * mat3(g.previous_model[0].xyz,g.previous_model[1].xyz,g.previous_model[2].xyz) +
        (vec3(g.previous_model[0].w,g.previous_model[1].w,g.previous_model[2].w) - g.previous_origin.xyz);
    previous_clip = (mix(vec4(previous_relative,1.0),
        vec4(relative + (g.camera_origin.xyz-g.previous_origin.xyz),1.0),bvec4(g.instance.y < 1.0)) * g.previous_view_projection).xyw;
}
)GLSL";

static const char *environment_geometry_fragment = R"GLSL(#version 450
layout(location=0) in vec2 surface_uv;
layout(location=1) in vec2 secondary_uv;
layout(location=2) in vec3 world_normal;
layout(location=3) in vec4 world_tangent;
layout(location=5) in vec3 current_clip;
layout(location=6) in vec3 previous_clip;
layout(set=0,binding=1,std140) uniform Material {
    vec4 tint;
    vec4 base_uv_transform;
    vec4 detail_uv_transform;
    vec4 normal_options; // strength, mip bias, flip backface, global mip bias
    vec4 base_options; // UV selection, tint-only amount, gain, motion override
    vec4 surface_options; // UV selection, roughness low/high, occlusion amount
    vec4 metal_options; // override selector, override value, motion tag, disable dielectric
    vec4 dielectric_options; // roughness weight, bias, metal weight, material class
} m;
layout(set=1,binding=0) uniform sampler2D base_map;
layout(set=1,binding=1) uniform sampler2D normal_map;
layout(set=1,binding=2) uniform sampler2D surface_map;
layout(push_constant) uniform Control { uint mode; } control;
layout(location=0) out vec4 hdr;
layout(location=1) out vec4 motion;
layout(location=2) out vec4 parameters;
layout(location=3) out vec4 packed_normal;
layout(location=4) out vec4 albedo;
void main() {
    vec2 detail_uv = mix(surface_uv,secondary_uv,vec2(m.surface_options.x)) * m.detail_uv_transform.xy + m.detail_uv_transform.zw;
    vec2 base_uv = mix(surface_uv,secondary_uv,vec2(m.base_options.x)) * m.base_uv_transform.xy + m.base_uv_transform.zw;
    vec4 base = texture(base_map,base_uv,m.normal_options.w);
    vec4 normal_texel = texture(normal_map,detail_uv,m.normal_options.y+m.normal_options.w);
    vec4 surface = texture(surface_map,detail_uv,m.normal_options.w);
    vec2 xy = vec2(normal_texel.a*normal_texel.r,normal_texel.g)*2.0-1.0;
    if (control.mode == 1u) xy=vec2(0.0);
    float handedness = world_tangent.w > 0.0 ? 1.0 : -1.0;
    float z = max(1.0000000168623835e-16,sqrt(1.0-clamp(dot(xy,xy),0.0,1.0)));
    float facing = gl_FrontFacing || m.normal_options.z <= 0.0 || control.mode == 2u ? 1.0 : -1.0;
    vec2 scaled = xy*m.normal_options.x;
    vec3 n=normalize(normalize(world_tangent.xyz*scaled.x + (cross(world_normal,world_tangent.xyz)*handedness)*scaled.y + world_normal*(z*facing)));
    vec2 oct=n.xz/dot(vec3(1.0),abs(n));
    if(n.y<=0.0) oct=(1.0-abs(oct.yx))*mix(vec2(-1.0),vec2(1.0),greaterThanEqual(oct,vec2(0.0)));
    float roughness=mix(m.surface_options.y,m.surface_options.z,surface.g);
    float metal=mix(surface.r,m.metal_options.y,clamp(m.metal_options.x-1.0,0.0,1.0));
    vec3 color=mix(clamp((base.rgb*m.tint.rgb)*m.base_options.z,vec3(0.0),vec3(1.0)),m.tint.rgb,vec3(m.base_options.y));
    uint material_class=uint(m.dielectric_options.w);
    vec2 velocity=current_clip.xy/max(current_clip.z,9.99999993922529e-09)-previous_clip.xy/max(previous_clip.z,9.99999993922529e-09);
    velocity.y=-velocity.y;
    vec2 encoded=mix((sqrt(sqrt(abs(velocity*0.5)))*vec2(ivec2(sign(velocity))))*0.5+0.5,vec2(0.5),vec2(m.base_options.w));
    float motion_flag=mix(0.0,0.699999988079071,m.base_options.w);
    hdr=vec4(0.0,0.0,0.0,0.5);
    motion=vec4(encoded,motion_flag>0.0?1.0:m.metal_options.z,motion_flag);
    parameters=vec4(metal,mix(1.0,surface.b,m.surface_options.w),
        (clamp((m.dielectric_options.x*roughness+m.dielectric_options.z*metal)+m.dielectric_options.y,0.0,1.0)*0.949999988079071+0.05000000074505806)*(1.0-m.metal_options.w),float(material_class/4u)*0.3333333432674408);
    packed_normal=vec4(oct*0.5+0.5,roughness,float(material_class%4u)*0.3333333432674408);
    albedo=vec4(color,0.0);
    if(control.mode==3u) albedo.rgb=vec3(0.0);
}
)GLSL";

static const char *environment_geometry_unlit = R"GLSL(#version 450
// Static unlit receiver variant: no alpha-reactive motion contribution.
layout(location=5) in vec3 current_clip;
layout(location=6) in vec3 previous_clip;
layout(set=0,binding=1,std140) uniform Material { vec4 tint; } m;
layout(push_constant) uniform Control { uint mode; } control;
layout(location=0) out vec4 hdr;
layout(location=1) out vec4 motion;
layout(location=2) out vec4 parameters;
layout(location=3) out vec4 packed_normal;
layout(location=4) out vec4 albedo;
void main() {
    vec2 velocity=current_clip.xy/max(current_clip.z,9.99999993922529e-09)-previous_clip.xy/max(previous_clip.z,9.99999993922529e-09);
    velocity.y=-velocity.y;
    vec2 encoded=(sqrt(sqrt(abs(velocity*0.5)))*vec2(ivec2(sign(velocity))))*0.5+0.5;
    hdr=vec4(0.0,0.0,0.0,0.5);
    motion=vec4(encoded,1.0,0.0);
    parameters=vec4(0.0,1.0,0.0,0.0);
    packed_normal=vec4(0.5,0.5,1.0,0.0);
    albedo=vec4(control.mode==3u?vec3(0.0):m.tint.rgb,0.0);
}
)GLSL";
