#pragma once

#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// A static, unskinned background producer. No file/capture knowledge.
// Call on the device's owning thread. Attachments and maps are borrowed; release
// this pass before destroying the device. Local devices are supported for tests.
class EnvironmentBackgroundPassRD : public RefCounted {
	GDCLASS(EnvironmentBackgroundPassRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID shader, vertices, indices, camera_buffer, material_buffer, globals, sampler;
	RID pipeline, maps_set;
	Vector<RID> bound_maps;
	RenderingDevice::VertexFormatID vertex_format = -1;
	RenderingDevice::FramebufferFormatID framebuffer_format = -1;
	bool plane = false;
	bool depth_only = false;
	RID keep(RID p_rid);
	static void _bind_methods();

public:
	bool initialize(RenderingDevice *p_device, const PackedByteArray &p_vertices, const PackedByteArray &p_indices, bool p_plane);
	bool draw(RID p_framebuffer, const PackedByteArray &p_geometry, const PackedByteArray &p_material, const TypedArray<RID> &p_maps, int p_control = 0);
	void release();
	~EnvironmentBackgroundPassRD();
};
