#pragma once
static const char *final_color_vertex = R"GLSL(#version 450
layout(location=0) out vec2 uv;
void main() {
    vec2 corner=vec2((uint(gl_VertexIndex)<<1u)&2u,uint(gl_VertexIndex)&2u);
    vec2 position=corner*2.0-1.0;
    gl_Position=vec4(position.x,-position.y,1.0,1.0);
    uv=vec2(corner.x,1.0-corner.y);
}
)GLSL";
static const char *final_color_fragment = R"GLSL(#version 450
#define RASTER
#extension GL_EXT_spirv_intrinsics : require
#ifdef RASTER
layout(location=0) in vec2 uv;
layout(location=0) out vec4 out_color;
#else
layout(local_size_x=8,local_size_y=8) in;
#endif
layout(set=0,binding=0) uniform sampler2D hdr_color;
layout(set=0,binding=1) uniform sampler2D bloom_color;
layout(set=0,binding=2) uniform sampler2D color_lut;
#ifndef RASTER
layout(set=0,binding=3,rgba8) uniform writeonly image2D graded_color;
#endif
layout(set=0,binding=4,rgba8) uniform writeonly image2D display_color;
layout(set=0,binding=5,std140) uniform Parameters {
    vec4 screen;
    vec4 controls; // exposure, sharpness, bloom mix, dither strength
    vec4 vignette_center;
    vec4 vignette_shape;
    vec4 vignette_color;
    vec4 lut;
    vec4 bloom;
    vec4 threshold;
    vec4 bloom_tint;
} p;
spirv_instruction(set="GLSL.std.450",id=79) float nmin(float,float);
spirv_instruction(set="GLSL.std.450",id=80) float nmax(float,float);
spirv_instruction(set="GLSL.std.450",id=79) vec3 nmin(vec3,vec3);
spirv_instruction(set="GLSL.std.450",id=80) vec3 nmax(vec3,vec3);
float luminance(vec3 v) { return v.b*0.5+(v.r*0.5+v.g); }
void main() {
#ifdef RASTER
    ivec2 pixel=ivec2(gl_FragCoord.xy),size=ivec2(p.screen.xy);
#else
    ivec2 pixel=ivec2(gl_GlobalInvocationID.xy),size=imageSize(graded_color);
    if(any(greaterThanEqual(pixel,size)))return;
    vec2 uv=(vec2(pixel)+0.5)*p.screen.zw;
#endif
    // E949 current-color identity has zero alpha, including packed HDR inputs.
    vec4 center=vec4(textureLod(hdr_color,uv,0.0).rgb,0.0);
    vec3 north=textureLod(hdr_color,uv+vec2(0,p.screen.w),0.0).rgb;
    vec3 west=textureLod(hdr_color,uv-vec2(p.screen.z,0),0.0).rgb;
    vec3 east=textureLod(hdr_color,uv+vec2(p.screen.z,0),0.0).rgb;
    vec3 south=textureLod(hdr_color,uv-vec2(0,p.screen.w),0.0).rgb;
    float ln=luminance(north),lw=luminance(west),lc=luminance(center.rgb),le=luminance(east),ls=luminance(south);
    vec3 low=nmin(nmin(north,nmin(west,east)),south),high=nmax(nmax(north,nmax(west,east)),south);
    vec3 bound=nmax(-(low*(0.25/high)),(1.0-high)*(1.0/((4.0*low)+(-4.0))));
    float contrast=nmax(nmax(ln,nmax(lw,lc)),nmax(le,ls))-nmin(nmin(ln,nmin(lw,lc)),nmin(le,ls));
    float sharp=(nmax(-0.1875,nmin(nmax(bound.r,nmax(bound.g,bound.b)),0.0))*p.controls.y)*
        ((-0.5)*clamp(abs((0.25*(((ln+lw)+le)+ls))-lc)*(1.0/contrast),0.0,1.0)+1.0);
    vec3 color=((sharp*(((north+west)+south)+east))+center.rgb)*(1.0/((4.0*sharp)+1.0))*p.controls.x;
    vec3 glow=textureLod(bloom_color,uv,0.0).rgb;
    float brightness=nmax(nmax(color.r,color.g),color.b);
    float knee=clamp(brightness-p.threshold.y,0.0,p.threshold.z);
    vec3 removed=(color*(nmax((p.threshold.w*knee)*knee,brightness-p.threshold.x)/nmax(brightness,0.0001)))*p.bloom.z;
    glow=mix(glow,pow(glow,vec3(0.33000001311302185))*1.4938000440597534-vec3(0.699999988079071),greaterThan(glow*(1.0-p.bloom.z),vec3(0.30000001192092896)));
    color=mix(color,(color-removed)+(glow*p.bloom_tint.rgb),vec3(p.controls.z));
    vec2 distance=abs(uv-p.vignette_center.xy)*mix(p.vignette_shape.x,1.0,p.vignette_center.w);
    float x=distance.x*mix(1.0,1.5*clamp(p.vignette_shape.x*1.0499999523162842,0.0,1.0),p.vignette_center.w);
    vec2 d=vec2(x,clamp(distance.y*mix(1.0,p.vignette_shape.x*2.0,p.vignette_center.w)+clamp(p.vignette_shape.x-2.799999952316284,0.0,1.0)*5.0,0.0,1.0));
    float aspect=p.screen.x/p.screen.y;
    d.x=x*mix(mix(1.0,aspect,p.vignette_shape.w),aspect*0.5625,p.vignette_center.w);
    d=pow(clamp(d,vec2(0),vec2(1)),vec2(p.vignette_shape.z));
    color*=mix(p.vignette_color.rgb,vec3(1),vec3(pow(clamp(1.0-dot(d,d),0.0,1.0),p.vignette_shape.y)));
    vec3 log_color=clamp(((log2(nmax(((color*p.lut.w)*5.555555820465088)+vec3(0.047995999455451965),vec3(0)))*0.3010300099849701)*0.244160994887352)+vec3(0.3860360085964203),vec3(0),vec3(1));
    float slice=log_color.z*p.lut.z,base=floor(slice);
    vec2 lut_uv=((log_color.xy*p.lut.z)*p.lut.xy)+(p.lut.xy*0.5);
    lut_uv.x+=base*p.lut.y;
    vec3 mapped=mix(textureLod(color_lut,lut_uv,0.0).rgb,textureLod(color_lut,lut_uv+vec2(p.lut.y,0),0.0).rgb,vec3(slice-base));
    vec3 encoded=mix(pow(abs(mapped),vec3(0.4166666567325592))*1.0549999475479126-vec3(0.054999999701976776),mapped*12.920000076293945,lessThanEqual(mapped,vec3(0.00313080009073019)));
    encoded+=((fract(vec3(dot(vec2(171,231),uv*p.screen.xy))*vec3(0.009708737954497337,0.014084506779909134,0.010309278033673763))-vec3(0.5))*vec3(0.003921568859368563))*p.controls.w;
#ifdef RASTER
    out_color=vec4(encoded,nmin(center.a,1.0));
#else
    imageStore(graded_color,pixel,vec4(encoded,nmin(center.a,1.0)));
#endif
    imageStore(display_color,ivec2(pixel.x,size.y-1-pixel.y),vec4(encoded,0));
}
)GLSL";
