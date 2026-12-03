#pragma once
#include "core/object/ref_counted.h"
#include "shared_geometry_rd.h"
#include "servers/rendering/rendering_device.h"

// Depth/stencil-only posed outline receivers; material maps and target borrowed.
class OutlineReceiverRD : public RefCounted {
	GDCLASS(OutlineReceiverRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID shared_shader;
	RID shader, camera, sampler;
	RenderingDevice::VertexFormatID vertex_format = -1;
	struct Surface { Ref<SharedGeometryRD> geometry; RID shader; RenderingDevice::VertexFormatID format = -1; float depth_offset = 0;  RID vertices, indices, bindings; bool hair = false; };
	Vector<Surface> surfaces;
	HashMap<int64_t, Vector<RID>> pipelines;
	RID keep(RID p_rid);
	static void _bind_methods();
public:
	bool configure(RenderingDevice *p_device, const PackedByteArray &p_camera);
	int add_surface(const PackedByteArray &p_vertices, const PackedByteArray &p_indices, RID p_width, RID p_mask, bool p_hair);
	int add_shared_surface(const Ref<SharedGeometryRD> &p_geometry, RID p_width, RID p_mask, float p_depth_offset, bool p_hair = false);
	bool draw(RID p_framebuffer, Vector2i p_size, const TypedArray<PackedByteArray> &p_changes, const PackedByteArray &p_visible);
	void release();
	~OutlineReceiverRD();
};
