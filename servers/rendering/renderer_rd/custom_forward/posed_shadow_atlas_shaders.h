#pragma once
inline constexpr const char *posed_shadow_vertex = R"B02SHADOW(
#version 450
layout(location=0) in vec3 world_position;
layout(location=1) in vec2 surface_uv;
layout(set=0,binding=2,std430) readonly buffer Light { mat4 light; vec4 origin; };
layout(set=0,binding=3,std430) readonly buffer Pose { mat4 delta; };
layout(location=0) out vec2 uv;
void main() {
    vec3 p=world_position+(delta*vec4(world_position-origin.xyz,1)).xyz;
    precise vec4 y=p.y*light[1];
    precise vec4 xy=fma(vec4(p.x),light[0],y);
    precise vec4 xyz=fma(vec4(p.z),light[2],xy);
    precise vec4 clip=xyz+light[3];
    gl_Position=vec4(clip.x,-clip.y,clip.zw);
    uv=surface_uv;
}
)B02SHADOW";
inline constexpr const char *posed_shadow_fragment = R"B02SHADOW(
#version 450
layout(set=0,binding=1) uniform sampler2D base_texture;
layout(push_constant,std430) uniform Material { uint mode; float alpha; float threshold; float lod_bias; } m;
layout(location=0) in vec2 uv;
void main() {
    if(m.mode==0u)return;
    precise float alpha=texture(base_texture,uv,m.lod_bias).a*m.alpha;
    if(m.mode==1u) {if(alpha-m.threshold<0.0)discard;}
    else {
        precise float noise_dot=dot(gl_FragCoord.xy,vec2(uintBitsToFloat(0x3d897143u),uintBitsToFloat(0x3bbf4590u)));
        precise float noise_mul=fract(noise_dot)*uintBitsToFloat(0x4253ee82u);
        float root_alpha=sqrt(alpha),noise=abs(fract(noise_mul));
        if(root_alpha-(root_alpha>=0.0?noise:-noise)<0.0)discard;
    }
}
)B02SHADOW";
