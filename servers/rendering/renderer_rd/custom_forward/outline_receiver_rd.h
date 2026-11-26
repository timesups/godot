#pragma once
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// Depth/stencil-only posed outline receivers; material maps and target borrowed.
class OutlineReceiverRD : public RefCounted {
	GDCLASS(OutlineReceiverRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID shader, camera, sampler;
	RenderingDevice::VertexFormatID vertex_format = -1;
	struct Surface { RID vertices, indices, bindings; bool hair = false; };
	Vector<Surface> surfaces;
	HashMap<int64_t, Vector<RID>> pipelines;
	RID keep(RID p_rid);
	static void _bind_methods();
public:
	bool configure(RenderingDevice *p_device, const PackedByteArray &p_camera);
	int add_surface(const PackedByteArray &p_vertices, const PackedByteArray &p_indices, RID p_width, RID p_mask, bool p_hair);
	bool draw(RID p_framebuffer, Vector2i p_size, const TypedArray<PackedByteArray> &p_changes, const PackedByteArray &p_visible);
	void release();
	~OutlineReceiverRD();
};
