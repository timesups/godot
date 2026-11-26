#pragma once
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// Single-frame far depth of field. Input color/depth are borrowed; all intermediate
// textures and pipelines are owned. Call on the device's rendering thread.
class SpatialDofRD : public RefCounted {
	GDCLASS(SpatialDofRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID inputs[2], textures[7], pipelines[5], sets[5];
	Vector2i size;
	RID keep(RID p_rid);
	static void _bind_methods();
public:
	bool configure(RenderingDevice *p_device, RID p_color, RID p_depth);
	bool render(Vector4 p_depth_reconstruction, Vector3 p_far_focus);
	RID get_texture(int p_index) const;
	void release();
	~SpatialDofRD();
};
