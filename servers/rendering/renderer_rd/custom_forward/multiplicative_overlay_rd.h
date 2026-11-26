#pragma once

#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// A fixed-pose multiplicative overlay consumer. No file/capture knowledge.
// Call on the device's owning thread. Attachments and maps are borrowed; release
// this pass before destroying the device. Local devices are supported for tests.
class MultiplicativeOverlayRD : public RefCounted {
	GDCLASS(MultiplicativeOverlayRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID shader, vertices, indices, camera_buffer, material_buffer, globals, sampler, linear_sampler, comparison_sampler;
	RID pipeline, maps_set;
	bool occlusion = false, exclude_normal_alpha = false;
	int stencil_reference = 4;
	Vector<RID> bound_maps;
	RenderingDevice::VertexFormatID vertex_format = -1;
	RenderingDevice::FramebufferFormatID framebuffer_format = -1;
	RID keep(RID p_rid);
	static void _bind_methods();

public:
	bool initialize(RenderingDevice *p_device, const PackedByteArray &p_vertices, const PackedByteArray &p_indices, bool p_occlusion, int p_stencil_reference, bool p_exclude_normal_alpha, bool p_repeat_color);
	bool draw(RID p_framebuffer, const PackedByteArray &p_camera, const PackedByteArray &p_material, const TypedArray<RID> &p_maps);
	void release();
	~MultiplicativeOverlayRD();
};
