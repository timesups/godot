#pragma once
static const char *local_visibility_vertex = R"LVSHADER(#version 450
#ifdef SHARED_CHARACTER_GEOMETRY
layout(location=7) in vec4 packed_reference;
#define reference_clip packed_reference.xywz
layout(location=0) in vec3 local_position;
#define posed_world (local_position+origin.xyz)
layout(location=8) in vec3 posed_normal;
layout(location=4) in vec2 mesh_uv;
#else
layout(location=0) in vec4 reference_clip;
layout(location=1) in vec3 posed_world;
layout(location=2) in vec3 posed_normal;
layout(location=3) in vec2 mesh_uv;
#endif
layout(set=0,binding=1,std430) readonly buffer Model { mat4 model; };
layout(set=0,binding=2,std430) readonly buffer Scene { mat4 vp; mat4 receiver[2]; vec4 origin; vec4 bias[2]; vec4 rect[2]; vec4 light[2]; };
layout(set=0,binding=5,std430) readonly buffer Raster { mat4 raster_to_model; mat4 reference_vp; };
layout(location=0) out vec2 uv;
layout(location=1) out vec3 normal;
layout(location=2) out vec3 world;
void main() {
 world=posed_world+((model-mat4(1))*vec4(posed_world-origin.xyz,1)).xyz;
#ifdef NATIVE_RECEIVER_CLIP
 gl_Position=reference_clip;
#else
 gl_Position=reference_clip+((vp*model-reference_vp)*raster_to_model)*vec4(reference_clip.xyw,1);
#endif
 normal=transpose(inverse(mat3(model)))*posed_normal;
 uv=mesh_uv;
}
)LVSHADER";
static const char *local_visibility_fragment = R"LVSHADER(#version 450
layout(set=0,binding=2,std430) readonly buffer Scene { mat4 vp; mat4 receiver[2]; vec4 origin; vec4 bias[2]; vec4 rect[2]; vec4 light[2]; };
layout(set=0,binding=3) uniform sampler2D base_map;
layout(set=0,binding=4) uniform sampler2DShadow atlas;
layout(location=0) in vec2 uv;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 world;
layout(location=0) out vec4 visibility;
float face_shadow_compare(sampler2DShadow atlas, vec2 uv, float depth) {
    return textureLod(atlas,vec3(uv,depth),0.0);
}

void face_shadow_tent_axis(float delta, out vec3 weights, out vec3 offsets) {
	float square = (delta + 0.5) * (delta + 0.5);
	float low_delta = min(delta, 0.0);
	float high_delta = max(delta, 0.0);
	vec3 low = vec3(0.16 * (0.5 * square - delta), 0.16 * (2.0 - delta - low_delta * low_delta), 0.16 * (delta + 1.0));
	vec3 high = vec3(0.16 * (1.0 - delta), 0.16 * (2.0 + delta - high_delta * high_delta), 0.08 * square);
	weights = low + high;
	offsets = high / weights + vec3(-2.5, -0.5, 1.5);
}

float face_shadow_atlas(sampler2DShadow atlas, mat4 world_to_shadow, vec4 atlas_rect,
		vec4 bias, vec3 world_position, vec3 normal, vec3 light_position) {
	vec3 radial = world_position - light_position;
	radial *= inversesqrt(max(dot(radial, radial), 0.000000000001));
	vec3 biased = world_position - radial * bias.x + normal * (bias.y * 5.0);
	vec4 clip = world_to_shadow * vec4(biased, 1.0);
	if (abs(clip.w) < 0.000000000001) {
		return 1.0;
	}
	vec3 projected = clip.xyz / clip.w;
	if (any(lessThanEqual(projected, vec3(0.0))) || any(greaterThanEqual(projected, vec3(1.0)))) {
		return 1.0;
	}
	vec2 uv = mix(atlas_rect.xy, atlas_rect.zw, projected.xy);
	vec2 size = vec2(textureSize(atlas, 0));
	vec2 center = floor(uv * size + 0.5);
	vec2 delta = uv * size - center;
	vec3 wx;
	vec3 wy;
	vec3 ox;
	vec3 oy;
	face_shadow_tent_axis(delta.x, wx, ox);
	face_shadow_tent_axis(delta.y, wy, oy);
	float result = 0.0;
	for (int y = 0; y < 3; y++) {
		for (int x = 0; x < 3; x++) {
			result += wx[x] * wy[y] * face_shadow_compare(atlas, (center + vec2(ox[x], oy[y])) / size, projected.z);
		}
	}
	return mix(1.0, result, bias.w);
}

void main() {
 if(texture(base_map,uv,-1.0).a<0.5) discard;
 vec3 n=normalize(normal)*(gl_FrontFacing?1.0:-1.0);
 visibility=vec4(face_shadow_atlas(atlas,receiver[0],rect[0],bias[0],world,n,light[0].xyz),
 face_shadow_atlas(atlas,receiver[1],rect[1],bias[1],world,n,light[1].xyz),0,1);
}
)LVSHADER";
