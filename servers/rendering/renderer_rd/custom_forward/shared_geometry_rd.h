#pragma once

#include "core/io/resource.h"
#include "core/templates/safe_refcount.h"
#include "servers/rendering/rendering_device.h"

// A versioned lease on MeshStorage, not another geometry allocator. Only the
// owning render thread resolves the private vertex/index views.
class SharedGeometryRD : public RefCounted {
	GDCLASS(SharedGeometryRD, RefCounted);
	Ref<Resource> source;
	RID mesh;
	uint64_t revision = 0;
	int surface = -1;
	// Caller owns pipelines; this table only rejects incompatible submitted views.
	HashMap<RID, RenderingDevice::VertexFormatID> pipeline_formats;
	static SafeNumeric<uint64_t> active_leases;
	static void _bind_methods();
	void *resolve() const;

public:
	Ref<SharedGeometryRD> retain_current() const;
	// Native pass adapters borrow these views only while this lease is current.
	bool get_draw_views(uint64_t p_input_mask, RID &r_vertices, RID &r_indices, RenderingDevice::VertexFormatID &r_format) const;
	static Dictionary get_global_statistics();
	bool acquire(const Ref<Resource> &p_mesh, int p_surface);
	bool is_current() const;
	Dictionary get_statistics() const;
	RID create_pipeline(RID p_shader, RID p_framebuffer, int64_t p_input_mask);
	bool draw(int64_t p_draw_list, RID p_pipeline, int64_t p_input_mask);
	void release();
	~SharedGeometryRD();
};
