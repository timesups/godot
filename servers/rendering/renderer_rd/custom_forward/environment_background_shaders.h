#pragma once
inline constexpr const char *environment_background_vertex = R"B02BG(
#version 450
layout(location=0) in vec3 position;
layout(location=1) in vec2 uv;
layout(set=0,binding=0,std140) uniform Geometry {
    layout(row_major) mat4 model;
    layout(row_major) mat4 previous_model;
    layout(row_major) mat4 view_projection;
    layout(row_major) mat4 previous_view_projection;
    vec4 camera_origin;
    vec4 previous_origin;
    vec4 jitter;
    vec4 instance;
} g;
layout(location=0) out vec2 surface_uv;
layout(location=1) out vec3 current_clip;
layout(location=2) out vec3 previous_clip;
void main() {
    vec3 pull=vec3(0);
    if(g.instance.w>0.0) {
        vec3 toward=g.camera_origin.xyz-(vec4(position,1)*g.model).xyz;
        float distance=length(toward);
        pull=((toward/distance)*(min(max(0.0,distance-1.0),g.instance.x)+0.001))*g.instance.w;
    }
    vec3 relative=(position*mat3(g.model[0].xyz,g.model[1].xyz,g.model[2].xyz)+
        (vec3(g.model[0].w,g.model[1].w,g.model[2].w)-g.camera_origin.xyz))+pull;
    vec4 clip=vec4(relative,1)*g.view_projection;
    vec2 projected=clip.xy-((g.jitter.zw*vec2(2,-2))*clip.w);
    gl_Position=vec4(projected.x,-projected.y,clip.zw);
    surface_uv=uv;
    current_clip=clip.xyw;
    vec3 previous=(position*mat3(g.previous_model[0].xyz,g.previous_model[1].xyz,g.previous_model[2].xyz)+
        (vec3(g.previous_model[0].w,g.previous_model[1].w,g.previous_model[2].w)-g.previous_origin.xyz))+pull;
    previous_clip=(mix(vec4(previous,1),vec4(relative+(g.camera_origin.xyz-g.previous_origin.xyz),1),
        bvec4(g.instance.y<1.0))*g.previous_view_projection).xyw;
}
)B02BG";
inline constexpr const char *environment_background_fragment = R"B02BG(
#version 450
layout(location=0) in vec2 surface_uv;
layout(location=1) in vec3 current_clip;
layout(location=2) in vec3 previous_clip;
layout(location=0) out vec4 hdr;
layout(location=1) out vec4 motion;
layout(set=0,binding=1,std140) uniform Material {
    layout(row_major) mat4 inverse_view_projection;
    layout(row_major) mat4 view;
    vec4 resolution;
    vec4 tint;
    vec4 overlay_color;
    vec4 overlay_uv;
    vec4 base_uv;
    vec4 options; // exposure, mip bias, SDF near, SDF far
    vec4 opacity; // vertex opacity, plane mode, gain, alpha
} m;
layout(set=1,binding=0) uniform sampler2D base_map;
layout(set=1,binding=1) uniform sampler2D overlay_map;
layout(push_constant) uniform Control {uint mode;} control;
void main() {
    vec4 base=texture(base_map,surface_uv*m.base_uv.xy+m.base_uv.zw,m.options.y);
    if(m.opacity.y<0.5) {
        vec4 color=m.tint*vec4(1,1,1,base.x);
        float alpha=clamp(color.a,0,1)*m.opacity.x;
        hdr=vec4(clamp(color.rgb/m.options.x,vec3(0),vec3(1000))*alpha,alpha);
    } else {
        vec4 color=base*m.tint;
        vec3 rgb=(color.rgb*m.opacity.z)/m.options.x;
        float alpha=color.a*m.opacity.w;
        vec2 screen=((gl_FragCoord.xy*m.resolution.zw)*2.0)-vec2(1);
        vec4 world=vec4(screen.x,-screen.y,gl_FragCoord.z,1)*m.inverse_view_projection;
        float view_depth=abs((vec4(world.xyz/world.w,1)*m.view).z);
        vec4 sdf=texture(overlay_map,surface_uv*m.overlay_uv.xy+m.overlay_uv.zw,m.options.y);
        float distance=0.5-sdf.x;
        float coverage=clamp(0.5-mix(distance,distance/length(vec2(dFdx(distance),dFdy(distance))),
            clamp((view_depth-m.options.z)/(m.options.w-m.options.z),0,1)),0,1);
        vec4 overlay=(((m.overlay_color*coverage)*clamp((alpha+sdf.a)*m.overlay_color.a,0,1))*sdf.a);
        if(control.mode==2u)overlay=vec4(0);
        hdr=vec4((overlay+vec4(rgb,color.a)).rgb,alpha);
    }
    if(control.mode==1u)hdr.rgb=vec3(0);
    vec2 delta=current_clip.xy/max(current_clip.z,1e-8)-previous_clip.xy/max(previous_clip.z,1e-8);
    delta.y=-delta.y;
    vec2 encoded=((sqrt(sqrt(abs(delta*0.5)))*vec2(ivec2(sign(delta))))*0.5)+vec2(0.5);
    motion=vec4(min(encoded,vec2(1)),1,0);
}
)B02BG";
