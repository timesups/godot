#pragma once
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// Nine-level spatial bloom. Borrowed HDR input; owned intermediate resources.
// Invoke on the rendering device's thread. Output 0..8 down, 9..16 up (small to large).
class SpatialBloomRD : public RefCounted {
	GDCLASS(SpatialBloomRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID input, textures[17], pipelines[3], sets[17];
	Vector2i sizes[9];
	RID keep(RID p_rid);
	static void _bind_methods();
public:
	bool configure(RenderingDevice *p_device, RID p_color);
	bool render(Vector4 p_threshold, float p_exposure, float p_scatter);
	RID get_texture(int p_index) const;
	void release();
	~SpatialBloomRD();
};
