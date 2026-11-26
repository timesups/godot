#pragma once
static const char *environment_deferred_vertex = R"GLSL(#version 450
layout(location=0) out vec2 screen_uv;
void main() {
    vec2 corner=vec2(float((uint(gl_VertexIndex)<<1u)&2u),float(uint(gl_VertexIndex)&2u));
    vec2 position=corner*2.-1.;
    gl_Position=vec4(position.x,-position.y,0.,1.);
    screen_uv=vec2(corner.x,1.-corner.y);
}
)GLSL";
static const char *environment_deferred_fragment = R"GLSL(#version 450
#extension GL_EXT_samplerless_texture_functions : require
// Static deferred environment variant. Input preparation rejects active local
// lights, extra AO/SSR and non-identity fog; those producers remain separate.
layout(location=0) in vec2 screen_uv;
layout(location=0) out vec4 hdr;
layout(set=0,binding=0) uniform sampler reflection_sampler;
layout(set=0,binding=1) uniform sampler point_sampler;
layout(set=0,binding=2) uniform sampler volume_repeat;
layout(set=0,binding=3) uniform sampler linear_sampler;
layout(set=0,binding=6) uniform texture2D capsule_texture;
layout(set=0,binding=7) uniform texture2D shadow_texture;
layout(set=0,binding=10) uniform texture2DArray reflections;
layout(set=0,binding=12) uniform texture2D brdf_lut;
layout(set=0,binding=14) uniform texture3D far_direction;
layout(set=0,binding=15) uniform texture3D middle_direction;
layout(set=0,binding=16) uniform texture3D near_direction;
layout(set=0,binding=17) uniform texture3D far_energy;
layout(set=0,binding=18) uniform texture3D middle_energy;
layout(set=0,binding=19) uniform texture3D near_energy;
layout(set=0,binding=22) uniform texture2D albedo_texture;
layout(set=0,binding=23) uniform texture2D normal_texture;
layout(set=0,binding=24) uniform texture2D parameter_texture;
layout(set=0,binding=25) uniform texture2D visibility_texture;
layout(set=0,binding=26) uniform texture2D depth_texture;
layout(set=0,binding=27) uniform texture2D shadow_tint;
layout(set=0,binding=28) uniform texture2D capsule_lut;
layout(set=0,binding=29,std140) uniform MainLight {
    vec4 direction; vec4 color; vec4 unused2; vec4 unused3; vec4 specular;
} light;
layout(set=0,binding=31,std140) uniform Capsule {
    vec4 unused0; vec4 unused1; vec4 lut_range; vec4 lut_domain;
} capsule;
layout(set=0,binding=33,std140) uniform Environment {
    layout(row_major) mat4 inverse_view_projection;
    layout(row_major) mat4 view;
    layout(row_major) mat4 inverse_view;
    vec4 camera_origin;
    vec4 resolution;
    vec4 indirect_scale;
    vec4 reflection_options;
    vec4 volume_origin;
    vec4 volume_cell;
    vec4 volume_shift;
    vec4 ambient_sh[3];
    vec4 options; // mip bias, orthographic flag, reflection mip count, conservative probes
    ivec4 mask_offsets;
} env;
struct ReflectionProbe {vec4 normalization;vec4 extent_layer;vec4 row0;vec4 row1;vec4 row2;vec4 fade_scale;vec4 options;vec4 origin;};
layout(set=0,binding=34,std140) uniform ReflectionData {
    vec4 grid;vec4 depth_size;vec4 depth_uv;vec4 ambient;
    ReflectionProbe probes[32];
} reflection_data;
layout(set=0,binding=36,std430) readonly buffer ProbeMasks {uint masks[];};
layout(push_constant) uniform Control {uint mode;} control;

vec3 decode_normal(vec2 encoded) {
    vec2 oct=encoded*2.0-1.0;vec3 n=vec3(oct.x,1.0-dot(vec2(1.0),abs(oct)),oct.y);
    if(n.y<0.0)n.xz=(1.0-abs(n.zx))*mix(vec2(-1.0),vec2(1.0),greaterThanEqual(n.xz,vec2(0.0)));
    return normalize(n);
}
vec2 reflection_uv(vec3 direction) {
    vec3 n=normalize(direction);vec3 signs=vec3(ivec3(sign(n)));n/=dot(n,signs);
    if(n.z<0.0)n.xy=signs.xy*(1.0-abs(n.yx));
    return ((n.xy*0.5+0.5)*reflection_data.depth_size.w)+reflection_data.depth_uv.ww;
}
vec2 integrated_brdf(float nv,float roughness) {
    float r2=roughness*roughness,nv2=nv*nv,nv3=nv2*nv;
    vec2 a=vec2(1.0,nv),b=vec2(1.0,r2);vec3 c=vec3(1.0,r2,(r2*r2)*r2);
    float scale=dot(mat2(vec2(0.03654630109667778,9.063199996948242),vec2(3.3270699977874756,-9.04755973815918))*a,b)/
        dot(mat3(vec3(1.,9.044010162353516,5.565889835357666),vec3(3.5968499183654785,-16.317399978637695,19.78860092163086),vec3(-1.3677200078964233,9.229490280151367,-20.212299346923828))*vec3(1.,nv2,nv3),c);
    float bias=dot(mat2(vec2(0.9904400110244751,1.296779990196228),vec2(-1.285140037536621,-0.7559069991111755))*a,b)/
        dot(mat3(vec3(1.,20.322500228881836,121.56300354003906),vec3(2.923379898071289,-27.03019905090332,626.1300048828125),vec3(59.418800354003906,222.5919952392578,316.62701416015625))*vec3(1.,nv,nv3),c);
    return vec2(scale,bias);
}
vec3 direct_light(vec3 n,vec3 view,vec3 diffuse,vec3 f0,float roughness,vec2 uv) {
    float shadow=texelFetch(shadow_texture,ivec2(gl_FragCoord.xy),0).r;
    if(shadow<=0.001 || control.mode==1u)return vec3(0.0);
    vec3 reflected=reflect(-view,n),direction=-light.direction.xyz;
    float alignment=dot(direction,reflected);vec3 tangent=reflected-direction*alignment;
    vec3 l=mix(reflected,normalize(direction*light.specular.z+(tangent*inversesqrt(max(0.00006103515625,dot(tangent,tangent))))*light.specular.y),bvec3(alignment<light.specular.z));
    vec3 h=l+view;h*=inversesqrt(max(0.00006103515625,dot(h,h)));
    float nl=clamp(dot(l,n),0.,1.),nh=clamp(dot(n,h),0.,1.),nv=clamp(dot(n,view),0.,1.);
    float alpha=roughness*roughness,a2=alpha*alpha;
    float denominator=(((nh*a2)-nh)*nh)+1.;
    float fresnel=1.-clamp(dot(view,h),0.,1.),f2=fresnel*fresnel;fresnel=(fresnel*f2)*f2;
    float visibility=0.5/((nl*sqrt((((-nv*a2)+nv)*nv)+a2)+nv*sqrt((((-nl*a2)+nl)*nl)+a2))+0.00009999999747378752);
    vec3 single=min((f0*(1.-fresnel)+vec3(fresnel))*((a2/(denominator*denominator))*visibility),vec3(2048.));
    float smoothness=1.-roughness;
    float average=min(0.9990000128746033,0.4092549979686737+smoothness*(1.049970030784607+smoothness*(-0.07619470357894897-0.38302600383758545*smoothness)));
    float remaining=1.-average;vec3 average_f=f0+(1.-f0)*0.0476190485060215;
    float lut_view=textureLod(sampler2D(brdf_lut,linear_sampler),vec2(nv,roughness)*0.96875+0.015625,0.).r;
    float lut_light=textureLod(sampler2D(brdf_lut,linear_sampler),vec2(nl,roughness)*0.96875+0.015625,0.).r;
    vec3 multiple=((average_f*(((lut_view*lut_light)*average)/remaining))*average_f)/(1.-average_f*remaining);
    vec3 color=(clamp((single+multiple)*light.specular.x,vec3(0.),vec3(1000.))*nl+diffuse*nl)*light.color.rgb;
    return mix(color,color*texture(sampler2D(shadow_tint,linear_sampler),vec2(shadow,0.5),env.options.x).rgb,vec3(1.-shadow))*min(textureLod(sampler2D(visibility_texture,linear_sampler),uv,0.).r,1.);
}
float volume_boundary(vec3 delta,float extent,float height,float scale) {
    return max(clamp((max(abs(delta.x),abs(delta.z))-extent)*scale,0.,1.),clamp((abs(delta.y)-height)*scale,0.,1.));
}
void accumulate_volume(texture3D energy,texture3D direction,vec3 position,float scale,float weight,bool clamp_edges,inout vec4 red,inout vec4 green,inout vec4 blue,inout float occlusion) {
    vec3 uv=((position*scale)+0.5)*env.volume_cell.xyz;uv-=floor(uv);
    if(clamp_edges)uv=clamp(uv,env.volume_cell.xyz*0.5,1.-env.volume_cell.xyz*0.5);
    vec3 amplitude=textureLod(sampler3D(energy,volume_repeat),uv,0.).rgb;
    float half_cell=env.volume_cell.y*0.5;vec3 packed_uv=vec3(uv.x,clamp(uv.y,half_cell,1.-half_cell)*0.3333333432674408,uv.z);
    vec4 r=textureLod(sampler3D(direction,linear_sampler),packed_uv,0.);
    vec3 g=textureLod(sampler3D(direction,linear_sampler),packed_uv+vec3(0.,0.3333333432674408,0.),0.).rgb;
    vec3 b=textureLod(sampler3D(direction,linear_sampler),packed_uv+vec3(0.,0.6666666865348816,0.),0.).rgb;
    red+=vec4((r.rgb*4.-2.)*amplitude.r,amplitude.r)*weight;
    green+=vec4((g*4.-2.)*amplitude.g,amplitude.g)*weight;
    blue+=vec4((b*4.-2.)*amplitude.b,amplitude.b)*weight;occlusion+=r.a*weight;
}
void irradiance_coefficients(vec3 position,vec3 normal,out vec4 red,out vec4 green,out vec4 blue) {
    vec2 pixel=vec2(uvec2(gl_FragCoord.xy));
    float noise=fract(52.98291778564453*fract(dot(pixel+vec2(2.0829999446868896,4.867000102996826)*float(int(env.volume_shift.x)),vec2(0.0671105608344078,0.005837149918079376))));
    vec3 sample_position=position+normal*0.25+vec3(((noise*2.)-1.)*0.20000000298023224);
    vec3 forward=vec3(0.,0.,1.)*mat3(env.inverse_view[0].xyz,env.inverse_view[1].xyz,env.inverse_view[2].xyz);
    float outer=volume_boundary(sample_position-(env.volume_origin.xyz+forward*(-env.volume_shift.w)),464.,208.,0.03125);
    red=vec4(0.);green=vec4(0.);blue=vec4(0.);float sky=1.,vertical=0.;
    if(env.volume_origin.w!=0. && outer<1. && control.mode!=2u) {
        float near_fade=volume_boundary(sample_position-(env.volume_origin.xyz+forward*(-env.volume_shift.y)),29.,13.,0.5);
        float middle_fade=volume_boundary(sample_position-(env.volume_origin.xyz+forward*(-env.volume_shift.z)),116.,52.,0.125);
        float occlusion=outer;
        if(near_fade<1.)accumulate_volume(near_energy,near_direction,sample_position,2.,1.-near_fade,false,red,green,blue,occlusion);
        if(middle_fade<1.)accumulate_volume(middle_energy,middle_direction,sample_position,0.5,near_fade*(1.-middle_fade),false,red,green,blue,occlusion);
        if(middle_fade>0.)accumulate_volume(far_energy,far_direction,sample_position,0.125,middle_fade*(1.-outer),true,red,green,blue,occlusion);
        float transfer=clamp(occlusion*2.-1.,0.,1.);vertical=transfer-outer;sky=(transfer+outer)*0.5;
    }
    vec4 a=env.ambient_sh[0];red+=vec4(a.x*sky,a.y*sky+(a.w*vertical)*0.5,a.z*sky,a.w*sky+(a.y*vertical)*0.375);
    a=env.ambient_sh[1];green+=vec4(a.x*sky,a.y*sky+(a.w*vertical)*0.5,a.z*sky,a.w*sky+(a.y*vertical)*0.375);
    a=env.ambient_sh[2];blue+=vec4(a.x*sky,a.y*sky+(a.w*vertical)*0.5,a.z*sky,a.w*sky+(a.y*vertical)*0.375);
}
mat4 sh_product(vec4 sh) {return mat4(sh,vec4(sh.yx,0.,0.),vec4(sh.z,0.,sh.x,0.),vec4(sh.w,0.,0.,sh.x))*0.2820947766304016;}
vec4 attenuate_sh(vec4 color,mat4 product) {
    vec4 sh=vec4(color.w*1.1283791065216064,color.y*(-0.9772049784660339),color.z*0.9772049784660339,color.x*(-0.9772049784660339))*product;
    return vec4(sh.x*0.8862269520759583,sh.w*(-1.0233267545700073),sh.y*(-1.0233267545700073),sh.z*1.0233267545700073).yzwx;
}
void capsule_irradiance(vec2 uv,inout vec4 red,inout vec4 green,inout vec4 blue) {
    vec4 coefficients=textureLod(sampler2D(capsule_texture,linear_sampler),uv,0.);
    if(control.mode==3u || !any(greaterThan(abs(coefficients),vec4(0.00009999999747378752))))return;
    float magnitude=length(coefficients.yzw),reduction=1.;uint squares=0u;
    while(magnitude>4.599999904632568){magnitude*=0.5;reduction*=0.5;squares++;}
    vec4 reduced=coefficients*reduction,axis=vec4(0.,reduced.yzw);
    float u=((((length(axis)*capsule.lut_domain.x)+capsule.lut_domain.y)*255.)+0.5)*0.00390625;
    vec2 radial=textureLod(sampler2D(capsule_lut,linear_sampler),vec2(u,0.5),0.).xy*capsule.lut_range.xy+capsule.lut_range.zw;
    vec4 sh=vec4(radial.x*3.544907808303833,axis.yzw*radial.y)*exp(reduced.x*0.2820947766304016);
    for(uint i=0u;i<squares;i++)sh*=sh_product(sh);
    mat4 product=sh_product(sh);red=attenuate_sh(red,product);green=attenuate_sh(green,product);blue=attenuate_sh(blue,product);
}
float reflection_normalization(float irradiance,float probe) {
    return (((((clamp(abs(irradiance/probe),0.,1.)*2.)+irradiance)/(2.+probe))-1.)*env.reflection_options.w)+1.;
}
vec3 reflection_light(vec3 position,vec3 normal,vec3 view,float roughness,vec3 irradiance) {
    if(control.mode==4u)return vec3(0.);
    vec3 ray=reflect(-view,normal);float lod=(env.options.z-1.)-(1.-1.2000000476837158*log2(max(roughness,0.001)));
    vec2 cell=floor(vec2(uvec2(gl_FragCoord.xy))*reflection_data.grid.w);
    float view_depth=abs((vec4(position,1.)*env.view).z);
    float depth_cell=floor(view_depth-reflection_data.depth_uv.y),clamped_cell=clamp(depth_cell,0.,reflection_data.depth_size.x-1.);
    uint mask;
    if(env.options.w>0.)mask=uint(env.mask_offsets.x);
    else mask=depth_cell<=clamped_cell?(masks[uint(env.mask_offsets.z+int(cell.x+cell.y*reflection_data.grid.x))]&masks[uint(env.mask_offsets.w+int(clamped_cell))]):0u;
    float luminance=dot(irradiance*env.indirect_scale.x,vec3(0.2126729041337967,0.7151522040367126,0.07217500358819962));
    vec3 color=vec3(0.);float remaining=1.;
    while(mask!=0u && remaining>0.009999999776482582) {
        uint index=uint(findLSB(mask));mask^=1u<<(index&31u);ReflectionProbe probe=reflection_data.probes[index];
        vec4 world=vec4(position,1.);vec3 local=vec3(dot(probe.row0,world),dot(probe.row1,world),dot(probe.row2,world));vec3 absolute=abs(local);
        if(any(greaterThan(absolute,probe.extent_layer.xyz)))continue;
        vec3 extent=probe.extent_layer.xyz*0.1,scaled=absolute*0.1,squared=scaled*scaled;
        vec3 fade=(probe.extent_layer.xyz-absolute)*probe.fade_scale.xyz;
        vec3 direction=ray;
        if(probe.options.x==1.) {
            vec3 local_ray=vec3(dot(probe.row0.xyz,ray),dot(probe.row1.xyz,ray),dot(probe.row2.xyz,ray));
            vec3 distance=mix((-probe.extent_layer.xyz-local)/local_ray,(probe.extent_layer.xyz-local)/local_ray,greaterThan(local_ray,vec3(0.)));
            direction=local+local_ray*min(min(distance.x,distance.y),distance.z);
        }
        float normalization=max(0.00009999999747378752,max(0.,dot(probe.normalization,vec4(normal,1.))));
        float weight=clamp(min(fade.x,min(fade.y,fade.z))*probe.options.y+(((((extent*extent).x-((squared.x+squared.y)+squared.z))*probe.fade_scale.x)*probe.fade_scale.x)*(1.-probe.options.y))*100.,0.,1.)*probe.options.w;
        color+=(((textureLod(sampler2DArray(reflections,reflection_sampler),vec3(reflection_uv(direction),probe.extent_layer.w),lod).rgb*probe.fade_scale.w)*reflection_normalization(luminance,normalization))*weight)*remaining;
        remaining*=1.-weight;
    }
    if(remaining>0.009999999776482582) {
        float normalization=max(0.00009999999747378752,max(0.,dot(reflection_data.ambient,vec4(normal,1.))));
        color+=(textureLod(sampler2DArray(reflections,reflection_sampler),vec3(reflection_uv(ray),0.),lod).rgb*reflection_normalization(luminance,normalization))*remaining;
    }
    return (color*env.reflection_options.z)*env.indirect_scale.y;
}
vec3 combine_indirect(vec3 diffuse,vec3 specular) {
    // Preserve the separately rounded diffuse/specular terms. Contracting this
    // final sum into a multiply-add changes a packed HDR rounding boundary.
    precise vec3 combined=diffuse+specular;
    return combined;
}
void main() {
    ivec2 pixel=ivec2(gl_FragCoord.xy);vec2 uv=gl_FragCoord.xy*env.resolution.zw;
    vec4 surface=texelFetch(parameter_texture,pixel,0),packed=texelFetch(normal_texture,pixel,0);
    vec3 normal=decode_normal(packed.xy);float roughness=packed.z;
    vec2 clip=uv*2.-1.;vec4 projected=vec4(clip.x,-clip.y,textureLod(sampler2D(depth_texture,point_sampler),uv,0.).r,1.)*env.inverse_view_projection;
    vec3 position=projected.xyz/projected.w;
    vec3 view=env.options.y==0.?env.camera_origin.xyz-position:env.view[2].xyz;view*=inversesqrt(max(dot(view,view),0.00000001));
    vec3 base=texelFetch(albedo_texture,pixel,0).rgb,metal=base*surface.x,diffuse=base-metal,f0=vec3(0.03999999910593033-0.03999999910593033*surface.x)+metal;
    float nv=max(0.,dot(normal,view));vec2 brdf=integrated_brdf(nv,roughness);vec3 integrated=f0*brdf.x+brdf.y;float total=brdf.x+brdf.y;
    vec4 red,green,blue;irradiance_coefficients(position,normal,red,green,blue);capsule_irradiance(uv,red,green,blue);
    vec3 irradiance=vec3(max(0.,dot(red.xyz,normal)+red.w),max(0.,dot(green.xyz,normal)+green.w),max(0.,dot(blue.xyz,normal)+blue.w));
    vec3 reflected=reflection_light(position,normal,view,roughness,irradiance);
    vec3 indirect=combine_indirect(((irradiance*diffuse)*env.indirect_scale.x)*surface.y,(reflected*(integrated+(f0*((1.-total)/total))*integrated))*surface.y);
    vec3 direct=direct_light(normal,view,diffuse,f0,roughness,uv);
    hdr=vec4(clamp(direct+indirect,vec3(0.),vec3(255.)),1.);
    if(control.mode==5u)hdr=vec4(direct,1.);
    if(control.mode==6u)hdr=vec4(indirect,1.);
    if(control.mode==7u)hdr=vec4(irradiance,1.);
    if(control.mode==8u)hdr=vec4(reflected,1.);
    if(control.mode==9u)hdr=vec4(brdf,total,1.);
    if(control.mode==10u)hdr=vec4(integrated,1.);
    if(control.mode==11u)hdr=vec4((reflected*(integrated+(f0*((1.-total)/total))*integrated))*surface.y,1.);
    if(control.mode==12u)hdr=vec4(((irradiance*diffuse)*env.indirect_scale.x)*surface.y,1.);
}
)GLSL";
