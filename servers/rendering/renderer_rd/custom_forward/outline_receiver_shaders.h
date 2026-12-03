#pragma once
static const char *outline_receiver_vertex = R"ORSHADER(#version 450
#ifdef SHARED_CHARACTER_GEOMETRY
layout(location=7) in vec4 packed_reference;
#define reference_clip packed_reference.xywz
layout(location=6) in vec4 extrusion;
layout(location=4) in vec2 mesh_uv;
#define uv_depth vec4(mesh_uv,draw.size_hair.w,0.0)
#else
layout(location=0) in vec4 reference_clip;
layout(location=1) in vec4 extrusion;
layout(location=2) in vec4 uv_depth;
#endif
layout(set=0,binding=1,std430) readonly buffer Camera { vec4 projection[3]; vec4 parameters; };
layout(set=0,binding=2) uniform sampler2D width_map;
layout(push_constant) uniform Draw { mat4 change; vec4 size_hair; } draw;
layout(location=0) out vec2 uv;
// Native VS expansion; exact atan branch and minimum-pixel constants.
vec2 posed_outline_offset(vec2 projected_normal, vec2 viewport,
        float clip_w, float projection_y, float width) {
    float q = -1.0/projection_y;
    float x = abs(q);
    float t = x < 1.0 ? x : 1.0/x;
    float t2 = t*t;
    float a = ((0.08729290217161179*t2-0.30189499258995056)*t2+1.0)*t;
    a = x < 1.0 ? a : 1.5707963705062866-a;
    a = q < 0.0 ? -a : a;
    vec2 offset = normalize(projected_normal)*vec2(viewport.y/viewport.x,1.0);
    offset *= (0.3926990330219269/a)*width;
    offset *= clamp(clip_w*a*114.59156799316406*0.04,0.0,1.0)*0.005;
    vec2 minimum = (vec2(1.0)/viewport)*clamp(clip_w,0.0,1.5707961320877075/a);
    return vec2(abs(offset.x)<minimum.x?minimum.x*sign(offset.x):offset.x,
                abs(offset.y)<minimum.y?minimum.y*sign(offset.y):offset.y);
}

void main() {
    vec4 base = reference_clip;
    uv = uv_depth.xy;
    base += draw.change * base;
    precise vec3 projected = extrusion.x*projection[0].xyz + extrusion.y*projection[1].xyz + extrusion.z*projection[2].xyz;
    vec4 normal_clip = vec4(projected.x,-projected.y,0,0);
    normal_clip += draw.change * normal_clip;
    vec2 weights = draw.size_hair.z > 0.0 ? textureLod(width_map,uv,0).rg : vec2(1);
    vec2 offset = posed_outline_offset(normal_clip.xy*vec2(1,-1),draw.size_hair.xy,base.w,parameters.x,extrusion.w);
    precise vec4 clip = base;
    clip.xy += offset*weights.r*vec2(1,-1);
    precise float z = -base.w + uv_depth.z*weights.g*(-0.1);
    clip.z = (fma(z,parameters.y,parameters.z)*base.w)/(-z);
    gl_Position = clip;
}
)ORSHADER";
static const char *outline_receiver_fragment = R"ORSHADER(#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 masked_output;
layout(set=0,binding=3) uniform sampler2D mask_map;
layout(push_constant) uniform Draw { mat4 change; vec4 size_hair; } draw;
void main() {
    masked_output=vec4(0);
    vec4 mask=texture(mask_map,uv,-1.0);
    if ((draw.size_hair.z>0.0 ? mask.r : mask.a)<0.5) discard;
}
)ORSHADER";
