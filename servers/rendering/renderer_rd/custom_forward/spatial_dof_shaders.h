#pragma once
static const char *spatial_dof_coc = R"GLSL(#version 450
layout(local_size_x=8, local_size_y=8) in;
layout(set=0,binding=0) uniform sampler2D scene_depth;
layout(set=0,binding=1,rg16f) uniform writeonly image2D coc;
layout(push_constant,std430) uniform Parameters {
    vec4 depth_reconstruction;
    vec4 near_focus;
    vec4 far_focus;
} params;
void main() {
    ivec2 pixel=ivec2(gl_GlobalInvocationID.xy);
    ivec2 size=imageSize(coc);
    if(any(greaterThanEqual(pixel,size))) return;
    float depth=textureLod(scene_depth,(vec2(pixel)+0.5)/vec2(size),0.0).r;
    float distance=params.depth_reconstruction.x<0.0 ? params.depth_reconstruction.z*depth+params.depth_reconstruction.w : 1.0/(params.depth_reconstruction.z*depth+params.depth_reconstruction.w);
    float near_coc=(params.near_focus.x==params.near_focus.y || params.near_focus.z==0.0)
        ? 0.0 : clamp((distance-params.near_focus.y)/(params.near_focus.x-params.near_focus.y),0.0,1.0);
    float far_coc=(params.far_focus.x==params.far_focus.y || params.far_focus.z==0.0)
        ? 0.0 : clamp((distance-params.far_focus.x)/(params.far_focus.y-params.far_focus.x),0.0,1.0);
    imageStore(coc,pixel,vec4(near_coc,far_coc,0.0,0.0));
}
)GLSL";
static const char *spatial_dof_down = R"GLSL(#version 450
layout(local_size_x=8,local_size_y=8) in;
layout(set=0,binding=0) uniform sampler2D scene_color;
layout(set=0,binding=1) uniform sampler2D full_coc;
layout(set=0,binding=2,rgba16f) uniform writeonly image2D down_color;
layout(set=0,binding=3,rg16f) uniform writeonly image2D down_coc;
void main() {
    ivec2 p=ivec2(gl_GlobalInvocationID.xy), size=imageSize(down_color);
    if(any(greaterThanEqual(p,size))) return;
    vec2 uv=(vec2(p)+0.5)/vec2(size), texel=1.0/vec2(textureSize(full_coc,0));
    vec2 coc=((textureLod(full_coc,uv+vec2(-0.5)*texel,0.0).rg
        +textureLod(full_coc,uv+vec2(0.5,-0.5)*texel,0.0).rg)
        +textureLod(full_coc,uv+vec2(-0.5,0.5)*texel,0.0).rg)
        +textureLod(full_coc,uv+vec2(0.5)*texel,0.0).rg;
    coc*=0.25;
    vec3 color=textureLod(scene_color,uv,0.0).rgb;
    color*=1.0/(dot(color,vec3(0.21267290413379669,0.71515220403671265,0.07217500358819962))+1.0);
    imageStore(down_color,p,vec4(max(color,vec3(0.0)),coc.x>0.0?-coc.x:coc.y));
    imageStore(down_coc,p,vec4(coc,0.0,0.0));
}
)GLSL";
static const char *spatial_dof_far = R"GLSL(#version 450
layout(local_size_x=8,local_size_y=8) in;
layout(set=0,binding=0) uniform sampler2D down_coc;
layout(set=0,binding=1) uniform sampler2D down_color;
#ifdef VERTICAL
layout(set=0,binding=2) uniform sampler2D component_real;
layout(set=0,binding=3) uniform sampler2D component_imaginary;
#endif
layout(set=0,binding=4,rgba16f) uniform writeonly image2D result_real;
#ifndef VERTICAL
layout(set=0,binding=5,rgba16f) uniform writeonly image2D result_imaginary;
#endif
layout(push_constant,std430) uniform Parameters { vec4 focus; } params;
const vec2 kernel[9]=vec2[](vec2(-0.002842,0.052536),vec2(0.046849,0.060761),vec2(0.092281,0.039693),vec2(0.117476,0.011971),vec2(0.124623,0.0),vec2(0.117476,0.011971),vec2(0.092281,0.039693),vec2(0.046849,0.060761),vec2(-0.002842,0.052536));
void main() {
    ivec2 p=ivec2(gl_GlobalInvocationID.xy),size=imageSize(result_real);
    if(any(greaterThanEqual(p,size))) return;
    vec2 inverse_size=1.0/vec2(size),uv=(vec2(p)+0.5)*inverse_size;
    float coc=textureLod(down_coc,uv,0.0).g;
    vec2 step_size=inverse_size*((coc*params.focus.x)*0.25);
    vec4 real=vec4(0.0),imaginary=vec4(0.0);
#ifndef VERTICAL
    if(coc!=0.0) {
        vec4 center=textureLod(down_color,uv,0.0);center.a=clamp(center.a,0.0,1.0);
        for(int i=-4;i<=4;i++) {
            vec2 sample_uv=clamp(uv+step_size*vec2(float(i),0.0),vec2(0.0001),vec2(0.9999));
            vec4 color=textureLod(down_color,sample_uv,0.0);color.a=clamp(color.a,0.0,1.0);
            if(color.a==0.0 || color.a*4.0<float(abs(i))) color=center;
            real+=color*kernel[i+4].x;imaginary+=color*kernel[i+4].y;
        }
    }
    imageStore(result_real,p,real);imageStore(result_imaginary,p,imaginary);
#else
    vec2 sums[4]=vec2[](vec2(0.0),vec2(0.0),vec2(0.0),vec2(0.0));
    for(int i=-4;i<=4;i++) {
        vec2 sample_uv=clamp(uv+step_size*vec2(0.0,float(i)),vec2(0.0001),vec2(0.9999));
        float alpha=clamp(textureLod(down_color,sample_uv,0.0).a,0.0,1.0);
        if(alpha==0.0 || alpha*4.0<float(abs(i))) sample_uv=uv;
        vec4 a=textureLod(component_real,sample_uv,0.0),b=textureLod(component_imaginary,sample_uv,0.0);
        for(int channel=0;channel<4;channel++)
            sums[channel]+=vec2(a[channel]*kernel[i+4].x-b[channel]*kernel[i+4].y,a[channel]*kernel[i+4].y+b[channel]*kernel[i+4].x);
    }
    const vec2 combine=vec2(0.767583,1.862321);
    imageStore(result_real,p,vec4(dot(sums[0],combine),dot(sums[1],combine),dot(sums[2],combine),dot(sums[3],combine)));
#endif
}
)GLSL";
static const char *spatial_dof_composite = R"GLSL(#version 450
layout(local_size_x=8,local_size_y=8) in;
layout(set=0,binding=0) uniform sampler2D scene_color;
layout(set=0,binding=1) uniform sampler2D full_coc;
layout(set=0,binding=2) uniform sampler2D far_color;
layout(set=0,binding=3,r11f_g11f_b10f) uniform writeonly image2D result_color;
// Fixed-frame near CoC is zero. A nonzero near blur requires the separate near chain.
void main() {
    ivec2 p=ivec2(gl_GlobalInvocationID.xy),size=imageSize(result_color);
    if(any(greaterThanEqual(p,size))) return;
    vec2 uv=(vec2(p)+0.5)/vec2(size);
    vec3 source=textureLod(scene_color,uv,0.0).rgb;
    vec3 blurred=textureLod(far_color,uv,0.0).rgb;
    blurred*=1.0/(1.0-dot(blurred,vec3(0.21267290413379669,0.71515220403671265,0.07217500358819962)));
    imageStore(result_color,p,vec4(mix(source,blurred,bvec3(textureLod(full_coc,uv,0.0).g>0.0)),0.0));
}
)GLSL";
