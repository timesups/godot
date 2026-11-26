#pragma once

#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// A fixed-pose translucent surface consumer. No file/capture knowledge.
// Call on the device's owning thread. Attachments and maps are borrowed; release
// this pass before destroying the device. Local devices are supported for tests.
class TranslucentSurfaceRD : public RefCounted {
	GDCLASS(TranslucentSurfaceRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID shader, vertices, indices, camera_buffer, material_buffer, instance_buffer, globals, sampler;
	RID pipeline, maps_set;
	Vector<RID> bound_maps;
	RenderingDevice::VertexFormatID vertex_format = -1;
	RenderingDevice::FramebufferFormatID framebuffer_format = -1;
	RID keep(RID p_rid);
	static void _bind_methods();

public:
	bool initialize(RenderingDevice *p_device, const PackedByteArray &p_vertices, const PackedByteArray &p_indices);
	bool draw(RID p_framebuffer, const PackedByteArray &p_camera, const PackedByteArray &p_material, const PackedByteArray &p_instance, const TypedArray<RID> &p_maps);
	void release();
	~TranslucentSurfaceRD();
};
