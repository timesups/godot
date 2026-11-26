#pragma once
static const char *character_visibility_compute = R"CVSHADER(#version 450
layout(local_size_x=8,local_size_y=8) in;
layout(set=0,binding=0) uniform sampler2D packed_normal;
layout(set=0,binding=1) uniform sampler2D screen_depth;
layout(set=0,binding=2,std430) readonly buffer Scene {
	mat4 vp; mat4 inverse_vp; mat4 ref_light; mat4 receiver;
	vec4 origin; vec4 light; vec4 bias_size;
};
layout(set=0,binding=3) uniform sampler2D atlas;
layout(set=0,binding=4,rg8) writeonly uniform image2D rg;
layout(set=0,binding=5,rgba32f) writeonly uniform image2D receiver_normals;
const vec2 g_poisson[16]=vec2[16](vec2(-0.9420162439346313,-0.3990621566772461),vec2(0.945586085319519,-0.7689072489738464),vec2(-0.09418410062789917,-0.929388701915741),vec2(0.3449593782424927,0.29387760162353516),vec2(-0.9158858060836792,0.457714319229126),vec2(-0.8154423236846924,-0.879124641418457),vec2(-0.3827754259109497,0.27676844596862793),vec2(0.9748439788818359,0.756483793258667),vec2(0.4432332515716553,-0.9751155376434326),vec2(0.5374298095703125,-0.47373420000076294),vec2(-0.2649691104888916,-0.4189302325248718),vec2(0.7919751405715942,0.19090187549591064),vec2(-0.2418884038925171,0.9970650672912598),vec2(-0.8140995502471924,0.914375901222229),vec2(0.19984126091003418,0.7864136695861816),vec2(0.14383161067962646,-0.1410079002380371));
const vec2 g_rotation[16]=vec2[16](vec2(-0.39965590834617615,0.9166651964187622),vec2(0.12451229989528656,-0.9922180771827698),vec2(0.8523542881011963,0.5229647159576416),vec2(-0.2293124943971634,0.9733529090881348),vec2(-0.7724061012268066,0.6351289749145508),vec2(0.7927525043487549,-0.6095436811447144),vec2(-0.5780497193336487,0.8160015940666199),vec2(-0.8311296105384827,-0.5560787916183472),vec2(0.8077948093414307,0.5894637703895569),vec2(0.4714154005050659,0.8819112777709961),vec2(-0.3139738142490387,-0.9494317173957825),vec2(-0.9450067281723022,-0.3270510137081146),vec2(-0.18503740429878235,-0.9827315211296082),vec2(-0.9337558746337891,0.35791051387786865),vec2(-0.9976140856742859,0.06903629750013351),vec2(0.30612778663635254,0.9519904255867004));
float character_g_filter(sampler2D atlas, ivec2 pixel, vec2 center, float receiver_depth) {
 vec2 r=g_rotation[(pixel.x%4)*4+pixel.y%4];
 mat2 turn=mat2(r,vec2(-r.y,r.x));
 float count=0.0, sum_depth=0.0;
 for(int tap=0;tap<16;tap++) {
  vec2 offset=(turn*g_poisson[tap])*(4.0/4096.0);
  vec4 delta=textureGather(atlas,(center+offset)*vec2(4.0,2.0),0)-vec4(receiver_depth);
  vec4 blocked=step(vec4(0),delta);
  count+=dot(blocked,vec4(1));
  sum_depth+=dot(delta,blocked);
 }
 if(count==0.0) return 1.0;
 float relative_depth=clamp((sum_depth*(1.0/count))*(1.0/receiver_depth),0.0,1.0);
 float coverage=clamp(count*(1.0/64.0),0.0,1.0);
 float t=2.0*coverage-1.0, s=sign(t), a=1.0-s*t;
 return min(1.0,0.5-0.5*(1.0-mix(a*a*a,a,relative_depth))*s);
}

float character_g_receiver(sampler2D atlas, ivec2 pixel, vec3 world, vec3 n,
		mat4 projection, vec3 light, vec2 bias) {
	float slope = 1.0-clamp(dot(n,light),0.0,0.9);
	#ifdef SPATIAL_CHARACTER_FILTER
	vec3 biased = (world-light*(slope*bias.x))+n*(slope*bias.y);
#else
	vec3 biased = fma(n,vec3(slope*bias.y),fma(-light,vec3(slope*bias.x),world));
	#endif
	vec3 projected = (projection*vec4(biased,1.0)).xyz;
	projected.z = max(projected.z,0.01);
	if (any(lessThanEqual(projected,vec3(0.0))) || any(greaterThanEqual(projected,vec3(1.0)))) {
		return 1.0;
	}
	float g = character_g_filter(atlas,pixel,projected.xy*vec2(0.25,0.5),projected.z);
	return g;
}

void main() {
	ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pixel,imageSize(rg)))) return;
	vec4 packed = texelFetch(packed_normal,pixel,0);
	float g = 1.0;
	if (packed.a > 0.0) {
		vec2 oct = packed.rg*2.0-1.0;
		vec3 n = vec3(oct.x,1.0-dot(abs(oct),vec2(1)),oct.y);
		if (n.y < 0.0) n.xz = (1.0-abs(n.zx))*mix(vec2(-1),vec2(1),greaterThanEqual(n.xz,vec2(0)));
		precise vec4 world = inverse_vp*vec4(vec2(pixel)*bias_size.zw*2.0-1.0,texelFetch(screen_depth,pixel,0).r,1.0);
		g = character_g_receiver(atlas,pixel,world.xyz/world.w,mat3(ref_light)*normalize(n),receiver,light.xyz,bias_size.xy);
	}
	imageStore(receiver_normals,pixel,vec4(packed.rg,0,packed.a>0.0 ? packed.a+packed.b : 0.0));
	imageStore(rg,pixel,vec4(1,g,0,1));
}
)CVSHADER";
