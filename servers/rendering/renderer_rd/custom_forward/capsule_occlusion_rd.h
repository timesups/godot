#pragma once

#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// Directional capsule coefficients; separate from character visibility and SSAO.
// Device-thread only. Caller owns framebuffer and input textures.
class CapsuleOcclusionRD : public RefCounted {
	GDCLASS(CapsuleOcclusionRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID shader, vertices, indices, parameters, globals, point_sampler, linear_sampler;
	RID pipeline, maps_set;
	RID depth_shader, depth_pipeline, depth_set, coefficients, half_depth, framebuffer;
	RID sampled_depth;
	Vector<RID> screen_owned;
	Vector2i screen_size;
	void release_screen();
	Vector<RID> bound_maps;
	RenderingDevice::VertexFormatID vertex_format = -1;
	RenderingDevice::FramebufferFormatID framebuffer_format = -1;
	RID keep(RID p_rid);
	static void _bind_methods();

public:
	bool initialize(RenderingDevice *p_device, const PackedByteArray &p_vertices, const PackedByteArray &p_indices);
	bool draw(RID p_framebuffer, const PackedByteArray &p_parameters, const TypedArray<RID> &p_maps, int p_capsule_count);
	bool render(const PackedByteArray &p_parameters, const TypedArray<RID> &p_maps, int p_capsule_count);
	RID get_texture() const { return coefficients; }
	RID get_depth() const { return half_depth; }
	void release();
	~CapsuleOcclusionRD();
};
