#pragma once
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// Posed character normal/coverage receivers. Raster state/mesh buffers are owned;
// scene parameters, material textures and target framebuffer remain caller-owned.
class CharacterReceiverRD : public RefCounted {
	GDCLASS(CharacterReceiverRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID shader, scene, raster, sampler;
	bool material_normals = false;
	RenderingDevice::VertexFormatID vertex_format = -1;
	struct Surface { RID vertices, indices, model, bindings; PackedByteArray flags; };
	Vector<Surface> surfaces;
	HashMap<int64_t, Vector<RID>> pipelines;
	RID keep(RID p_rid);
	static void _bind_methods();
public:
	bool configure(RenderingDevice *p_device, RID p_scene, const PackedByteArray &p_raster, bool p_reference_clip, bool p_material_normals = false);
	int add_surface(const PackedByteArray &p_vertices, const PackedByteArray &p_indices, RID p_mask, RID p_normal, const PackedByteArray &p_flags);
	bool draw(RID p_framebuffer, const TypedArray<PackedByteArray> &p_models, const PackedByteArray &p_visible);
	void release();
	~CharacterReceiverRD();
};
