#pragma once
#include "core/object/ref_counted.h"
#include "shared_geometry_rd.h"
#include "servers/rendering/rendering_device.h"

// Posed local-light shadow receivers. All raster state/mesh buffers are owned;
// atlas, material mask and target framebuffer remain caller-owned.
class LocalVisibilityRD : public RefCounted {
	GDCLASS(LocalVisibilityRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID shared_shader;
	RID shader, scene, raster, sampler, shadow_sampler, atlas;
	RenderingDevice::VertexFormatID vertex_format = -1;
	struct Surface { Ref<SharedGeometryRD> geometry; RID shader; RenderingDevice::VertexFormatID format = -1; float depth_offset = 0;  RID vertices, indices, model, bindings; bool two_sided = false; };
	Vector<Surface> surfaces;
	HashMap<int64_t, Vector<RID>> pipelines;
	RID keep(RID p_rid);
	static void _bind_methods();
public:
	bool configure(RenderingDevice *p_device, RID p_atlas, const PackedByteArray &p_raster, bool p_reference_clip);
	int add_surface(const PackedByteArray &p_vertices, const PackedByteArray &p_indices, RID p_mask, bool p_two_sided);
	int add_shared_surface(const Ref<SharedGeometryRD> &p_geometry, RID p_mask, bool p_two_sided);
	bool draw(RID p_framebuffer, const PackedByteArray &p_scene, const TypedArray<PackedByteArray> &p_models, const PackedByteArray &p_visible);
	void release();
	~LocalVisibilityRD();
};
