#pragma once

#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// A static, unskinned environment surface producer. No file/capture knowledge.
// Call on the device's owning thread. Attachments and maps are borrowed; release
// this pass before destroying the device. Local devices are supported for tests.
class EnvironmentGeometryPassRD : public RefCounted {
	GDCLASS(EnvironmentGeometryPassRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID shader, vertices, indices, camera_buffer, material_buffer, globals, sampler;
	RID pipeline, maps_set;
	Vector<RID> bound_maps;
	RenderingDevice::VertexFormatID vertex_format = -1;
	RenderingDevice::FramebufferFormatID framebuffer_format = -1;
	bool unlit = false;
	RID keep(RID p_rid);
	static void _bind_methods();

public:
	bool initialize(RenderingDevice *p_device, const PackedByteArray &p_vertices, const PackedByteArray &p_uvs, const PackedByteArray &p_indices, bool p_unlit);
	bool draw(RID p_framebuffer, const PackedByteArray &p_geometry, const PackedByteArray &p_material, const TypedArray<RID> &p_maps, int p_control = 0);
	void release();
	~EnvironmentGeometryPassRD();
};

// Per-viewport geometry attachments. Resize/release invalidates returned RIDs.
// configure_with_depth borrows a compatible viewport depth; it is never freed here.
class EnvironmentGeometryBufferRD : public RefCounted {
	GDCLASS(EnvironmentGeometryBufferRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> textures;
	Vector<RID> auxiliary;
	RID framebuffer;
	RID borrowed_depth;
	RID normal_framebuffer, lighting_framebuffer, background_framebuffer, depth_framebuffer, depth_pipeline, depth_set;
	Vector2i size;
	static void _bind_methods();

public:
	bool configure(RenderingDevice *p_device, Vector2i p_size);
	bool configure_with_depth(RenderingDevice *p_device, Vector2i p_size, RID p_depth);
	void begin_frame();
	void prepare_lighting();
	bool resolve_color_handoff();
	RID get_framebuffer() const { return framebuffer; }
	RID get_normal_framebuffer() const { return normal_framebuffer; }
	RID get_lighting_framebuffer() const { return lighting_framebuffer; }
	RID get_background_framebuffer() const { return background_framebuffer; }
	RID get_texture(int p_index) const;
	void release();
	~EnvironmentGeometryBufferRD();
};
