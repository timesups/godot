#pragma once
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// Standard posed receiver stream: reference clip at offset0, stride48 bytes.
class ReceiverPlaneRD : public RefCounted {
	GDCLASS(ReceiverPlaneRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID shader, vertices, indices;
	RenderingDevice::VertexFormatID vertex_format = -1;
	HashMap<int64_t, RID> pipelines;
	RID keep(RID p_rid);
	static void _bind_methods();
public:
	bool initialize(RenderingDevice *p_device, const PackedByteArray &p_vertices, const PackedByteArray &p_indices);
	bool draw(RID p_framebuffer, const PackedByteArray &p_delta);
	void release();
	~ReceiverPlaneRD();
};
