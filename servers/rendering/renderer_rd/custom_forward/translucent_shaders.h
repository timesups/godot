#pragma once
static const char *translucent_vertex=R"GLSL(#version 450
layout(set=0,binding=0,std140) uniform Camera {
layout(row_major) mat4 view;
layout(row_major) mat4 inverse_view_projection;
layout(row_major) mat4 view_projection;
vec4 camera_origin;
layout(row_major) mat4 previous_view_projection;
vec4 previous_origin;
vec4 screen;
vec4 viewport;
vec4 jitter;
vec4 mip_bias;
vec4 exposure;
vec4 time;
vec4 scene_tint_saturation;
} camera;
layout(set=0,binding=1,std140) uniform Material {
vec4 intensity;
vec4 opacity;
vec4 ignore_vertex_color;
vec4 red_as_alpha;
vec4 uv_rotation_degrees;
vec4 alternate_uv;
vec4 distance_fade_enabled;
vec4 near_fade_start;
vec4 near_fade_end;
vec4 far_fade_start;
vec4 far_fade_end;
vec4 motion_strength;
vec4 exposure_weight;
vec4 uv_animation_scale;
vec4 boost_threshold;
vec4 boost_gain;
vec4 motion_reactivity;
vec4 alpha_cutoff;
vec4 force_far_depth;
vec4 edge_expansion;
vec4 motion_weight;
vec4 ignore_instance_color_subtraction;
vec4 tint;
vec4 uv_animation;
vec4 uv_transform;
} material;
layout(set=0,binding=2,std140) uniform Instance { layout(row_major) mat4 model; layout(row_major) mat4 previous_model; vec4 motion_flags; vec4 color_subtraction; } instance;
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in vec3 origin;
layout(location=0) out vec4 surface_uv;
layout(location=3) out vec4 surface_color;
layout(location=4) out vec3 current_clip;
layout(location=5) out vec3 previous_clip;
vec4 vertex_color=vec4(1),input_uv,particle_origin,previous_position;
// Original static geometry. Uniform layout is supplied by the diagnostic adapter.
void translucent_vertex() {
    mat4 model=instance.model;
    mat3 basis=mat3(model[0].xyz,model[1].xyz,model[2].xyz);
    vec3 position=(position*basis)+(vec3(model[0].w,model[1].w,model[2].w)-camera.camera_origin.xyz);
    vec3 normal=(vec3(1.0/dot(model[0].xyz,model[0].xyz),1.0/dot(model[1].xyz,model[1].xyz),1.0/dot(model[2].xyz,model[2].xyz))*normal)*basis;
    vec4 clip=vec4(position,1.0)*camera.view_projection;
    float angle=radians(material.uv_rotation_degrees.x);
    float cosine=cos(angle),sine=sin(angle);
    vec2 uv=mix(input_uv.xy,((input_uv.zw*material.uv_animation_scale.x)-(particle_origin.xy*material.uv_animation_scale.x))+particle_origin.xy,bvec2(material.alternate_uv.x!=0.0));
    uv=(uv+(material.uv_animation.xy*camera.time.w))+(material.uv_animation.zw*(particle_origin.x*material.uv_animation_scale.x));
    uv=(((mat2(vec2(cosine,-sine),vec2(sine,cosine))*(uv-vec2(0.5)))+vec2(0.5))*material.uv_transform.xy)+material.uv_transform.zw;
    vec3 normal_unit=normal*inversesqrt(max(1.1754943508222875079687365372222e-38,dot(normal,normal)));
    vec3 camera_direction=normalize(camera.camera_origin.xyz-(vec4(particle_origin.xyz,1.0)*model).xyz);
    vec3 edge=normalize(cross(normal_unit,camera_direction));
    vec2 expansion=((normalize((edge*mat3(camera.view_projection[0].xyz,camera.view_projection[1].xyz,camera.view_projection[2].xyz)).xy)*vec2(camera.viewport.y/camera.viewport.x,1.0))*material.edge_expansion.x)*0.00999999977648258209228515625;
    vec2 minimum=(vec2(0.75)/vec2(min(camera.viewport.x,camera.viewport.y)))*clip.w;
    vec2 projected=(clip.xy-((camera.jitter.zw*vec2(2.0,-2.0))*clip.w))+mix(expansion,minimum*vec2(ivec2(sign(expansion))),lessThan(abs(expansion),minimum));
    gl_Position=vec4(projected.x,-projected.y,material.force_far_depth.x!=0.0?0.0:clip.z,clip.w);
    surface_uv=vec4(input_uv.xy,uv);
    surface_color=mix(vertex_color*(vec4(1.0)-instance.color_subtraction),vertex_color,bvec4(material.ignore_instance_color_subtraction.x!=0.0));
    current_clip=clip.xyw;
    mat4 previous_model=instance.previous_model;
    vec3 previous_position=(mix(previous_position.xyz,position,bvec3(instance.motion_flags.x<1.0))*mat3(previous_model[0].xyz,previous_model[1].xyz,previous_model[2].xyz))+(vec3(previous_model[0].w,previous_model[1].w,previous_model[2].w)-camera.previous_origin.xyz);
    previous_clip=(mix(vec4(previous_position,1.0),vec4(position+(camera.camera_origin.xyz-camera.previous_origin.xyz),1.0),bvec4(instance.motion_flags.y<1.0))*camera.previous_view_projection).xyw;
}

void main(){input_uv=vec4(uv,0,1);particle_origin=vec4(origin,1);previous_position=particle_origin;translucent_vertex();}
)GLSL";
static const char *translucent_fragment=R"GLSL(#version 450
layout(set=0,binding=0,std140) uniform Camera {
layout(row_major) mat4 view;
layout(row_major) mat4 inverse_view_projection;
layout(row_major) mat4 view_projection;
vec4 camera_origin;
layout(row_major) mat4 previous_view_projection;
vec4 previous_origin;
vec4 screen;
vec4 viewport;
vec4 jitter;
vec4 mip_bias;
vec4 exposure;
vec4 time;
vec4 scene_tint_saturation;
} camera;
layout(set=0,binding=1,std140) uniform Material {
vec4 intensity;
vec4 opacity;
vec4 ignore_vertex_color;
vec4 red_as_alpha;
vec4 uv_rotation_degrees;
vec4 alternate_uv;
vec4 distance_fade_enabled;
vec4 near_fade_start;
vec4 near_fade_end;
vec4 far_fade_start;
vec4 far_fade_end;
vec4 motion_strength;
vec4 exposure_weight;
vec4 uv_animation_scale;
vec4 boost_threshold;
vec4 boost_gain;
vec4 motion_reactivity;
vec4 alpha_cutoff;
vec4 force_far_depth;
vec4 edge_expansion;
vec4 motion_weight;
vec4 ignore_instance_color_subtraction;
vec4 tint;
vec4 uv_animation;
vec4 uv_transform;
} material;
layout(set=1,binding=0) uniform texture2D color_map;
layout(set=1,binding=1) uniform sampler color_sampler;
layout(location=0) in vec4 surface_uv;
layout(location=3) in vec4 surface_color;
layout(location=4) in vec3 current_clip;
layout(location=5) in vec3 previous_clip;
layout(location=0) out vec4 output_color;
layout(location=1) out vec4 output_motion;
// Complete fragment arithmetic; binding declarations are provided by the adapter.
void main() {
    vec2 ndc=(gl_FragCoord.xy*camera.screen.zw)*2.0-vec2(1.0);
    vec4 relative=vec4(ndc.x,-ndc.y,gl_FragCoord.z,1.0)*camera.inverse_view_projection;
    float distance_to_camera=abs((vec4(relative.xyz/vec3(relative.w),1.0)*camera.view).z);
    vec4 color=material.tint*mix(surface_color,vec4(1.0),bvec4(material.ignore_vertex_color.x!=0.0));
    color.rgb=(color.rgb*material.intensity.x)/vec3(mix(1.0,camera.exposure.x,material.exposure_weight.x));
    color.a*=material.opacity.x;
    vec4 texel=texture(sampler2D(color_map,color_sampler),surface_uv.zw,camera.mip_bias.x);
    color*=mix(texel,vec4(1.0,1.0,1.0,texel.r),vec4(material.red_as_alpha.x));
    color.rgb=clamp(color.rgb+max(color.rgb-vec3(material.boost_threshold.x),vec3(0.0))*material.boost_gain.x,vec3(0.0),vec3(1000.0));
    float fade=material.distance_fade_enabled.x!=0.0?clamp((distance_to_camera-material.near_fade_start.x)/(material.near_fade_end.x-material.near_fade_start.x),0.0,1.0)*clamp((distance_to_camera-material.far_fade_start.x)/(material.far_fade_end.x-material.far_fade_start.x),0.0,1.0):1.0;
    color.a=clamp(color.a*fade,0.0,1.0);
    if(clamp(color.a,0.0,1.0)<material.alpha_cutoff.x)discard;
    const vec3 luminance=vec3(0.21267290413379669189453125,0.715152204036712646484375,0.072175003588199615478515625);
    vec3 final_color=mix(vec3(dot(color.rgb,luminance)),color.rgb,vec3(camera.scene_tint_saturation.w))*camera.scene_tint_saturation.xyz;
    output_color=vec4(final_color,clamp(color.a,0.0,1.0));
    vec2 velocity=(current_clip.xy/vec2(max(current_clip.z,9.9999999392252902907785028219223e-09)))-(previous_clip.xy/vec2(max(previous_clip.z,9.9999999392252902907785028219223e-09)));
    velocity.y=-velocity.y;
    vec2 encoded=min((((sqrt(sqrt(abs(velocity*0.5)))*vec2(ivec2(sign(velocity))))*0.5)+vec2(0.5))*clamp((material.motion_weight.x+1.0)-material.motion_reactivity.x,0.0,1.0),vec2(1.0));
    float responsive=(material.motion_strength.x*material.motion_reactivity.x)*float(clamp(max(dot(color.rgb,luminance)*color.a,color.a)*10.0,0.0,1.0)>0.5);
    float moving=float(length(((vec4(0.0,0.0,0.0,1.0)*camera.view_projection)-(vec4(0.0,0.0,0.0,1.0)*camera.previous_view_projection)).xy)>0.001000000047497451305389404296875);
    output_motion=vec4(encoded,1.0,responsive*moving);
}
)GLSL";
