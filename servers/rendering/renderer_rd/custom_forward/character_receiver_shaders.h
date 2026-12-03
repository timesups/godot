#pragma once
static const char *character_receiver_vertex = R"CRSHADER(#version 450
invariant gl_Position;
#ifdef SHARED_CHARACTER_GEOMETRY
layout(location=7) in vec4 packed_reference;
#define reference_clip packed_reference.xywz
layout(location=8) in vec3 posed_normal;
layout(location=4) in vec2 mesh_uv;
layout(location=9) in vec4 posed_tangent;
#else
layout(location=0) in vec4 reference_clip;
layout(location=1) in vec3 posed_world;
layout(location=2) in vec3 posed_normal;
layout(location=3) in vec2 mesh_uv;
layout(location=4) in vec4 posed_tangent;
#endif
layout(set=0,binding=1,std430) readonly buffer Model { mat4 model; };
layout(set=0,binding=2,std430) readonly buffer Scene {
	mat4 vp; mat4 inverse_vp; mat4 ref_light; mat4 receiver;
	vec4 origin; vec4 light; vec4 bias_size;
};
layout(set=0,binding=6,std430) readonly buffer CaptureRaster { mat4 raster_to_model; mat4 reference_vp; };
layout(set=0,binding=7,std430) readonly buffer DrawView { mat4 draw_projection; mat4 draw_camera; uint draw_view_mode; };

layout(location=0) out vec2 uv;
layout(location=1) out vec3 normal;
layout(location=2) out vec4 tangent;
void main() {

#ifdef NATIVE_RECEIVER_CLIP
	gl_Position=reference_clip;
#else
	gl_Position=reference_clip+((vp*model-reference_vp)*raster_to_model)*vec4(reference_clip.xyw,1);
	// Match the spatial color shader's operation order, including modelview.
	// Captured clip arithmetic remains authoritative for unchanged reference draws.
	bool moved = any(notEqual(model[0],vec4(1,0,0,0))) || any(notEqual(model[1],vec4(0,1,0,0))) || any(notEqual(model[2],vec4(0,0,1,0))) || any(notEqual(model[3],vec4(0,0,0,1)));
	if(draw_view_mode == 1u || (draw_view_mode == 2u && moved)) {
		mat4 modelview = draw_camera * model;
		gl_Position = (draw_projection * (modelview * raster_to_model)) * vec4(reference_clip.xyw,1);
	}
#endif
	normal = transpose(inverse(mat3(model)))*posed_normal;
	tangent = vec4(mat3(model)*posed_tangent.xyz,posed_tangent.w*sign(determinant(mat3(model))));
	uv = mesh_uv;
}
)CRSHADER";
static const char *character_receiver_fragment = R"CRSHADER(#version 450
layout(set=0,binding=4) uniform sampler2D base_map;
layout(set=0,binding=5) uniform sampler2D normal_map;
layout(location=0) in vec2 uv;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 tangent;
layout(location=0) out vec4 normal_and_coverage;
layout(push_constant) uniform Receiver { uint mask_mode; uint geometric_normal;
#ifdef MATERIAL_NORMALS
 uint two_sided; float classification;
#endif
} receiver;
void main() {
	vec4 mask = texture(base_map,uv,-1.0);
	if (receiver.mask_mode == 2 && mask.r < 0.5) discard;
	if (receiver.mask_mode == 1 && mask.a < 0.5) discard;
	vec4 sampled_normal = texture(normal_map,uv,-1.0);
	vec2 xy = sampled_normal.rg*2.0-1.0;
#ifdef MATERIAL_NORMALS
 if(receiver.mask_mode!=2) xy=vec2(sampled_normal.a*sampled_normal.r,sampled_normal.g)*2.0-1.0;
#endif
	vec3 tn = vec3(xy,sqrt(1.0-clamp(dot(xy,xy),0.0,1.0)));
	vec3 n = normalize(mat3(tangent.xyz,cross(normal,tangent.xyz)*tangent.w,normal)*tn);
	if (receiver.geometric_normal != 0) n = normalize(normal);
	n *= gl_FrontFacing ? 1.0 : -1.0;
	n = normalize(n);
	vec2 oct = n.xz/dot(abs(n),vec3(1));
	if (n.y <= 0.0) oct = (1.0-abs(oct.yx))*mix(vec2(-1),vec2(1),greaterThanEqual(oct,vec2(0)));
	#ifdef MATERIAL_NORMALS
 normal_and_coverage=vec4(oct*0.5+0.5,0,receiver.classification);
#else
 normal_and_coverage = vec4(oct*0.5+0.5,receiver.mask_mode==2 ? 1.0 : 0.0,1);
#endif
}
)CRSHADER";
