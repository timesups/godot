#pragma once
#include "core/object/ref_counted.h"
#include "shared_geometry_rd.h"
#include "servers/rendering/rendering_device.h"

// Static posed-world mesh atlas, reverse-Z D16. Borrowed mask textures; all
// buffers, atlas and raster state owned here. Call on the device owning thread.
class PosedShadowAtlasRD : public RefCounted {
	GDCLASS(PosedShadowAtlasRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID texture, framebuffer, shader, pipeline, sampler, light_buffer;
	RenderingDevice::VertexFormatID vertex_format = -1;
	Vector2i size;
	float bias = 0, slope = 0;
	RID shared_shader;
	struct Surface { Ref<SharedGeometryRD> geometry; RID pipeline; RID vertices, indices, pose, bindings; PackedByteArray material; };
	Vector<Surface> surfaces;
	RID keep(RID p_rid);
	static void _bind_methods();

public:
	bool configure(RenderingDevice *p_device, Vector2i p_size, float p_bias, float p_slope);
	int add_surface(const PackedByteArray &p_vertices, const PackedByteArray &p_indices, RID p_mask, const PackedByteArray &p_material);
	int add_shared_surface(const Ref<SharedGeometryRD> &p_geometry, RID p_mask, const PackedByteArray &p_material);
	bool draw_tile(Rect2i p_tile, const PackedByteArray &p_light, const TypedArray<PackedByteArray> &p_poses, const PackedByteArray &p_visible);
	RID get_texture() const { return texture; }
	void release();
	~PosedShadowAtlasRD();
};
