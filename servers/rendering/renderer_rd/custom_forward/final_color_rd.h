#pragma once
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// Borrowed HDR/Bloom/strip LUT; owned RGBA8 grade/display outputs. No temporal input.
class FinalColorRD : public RefCounted {
	GDCLASS(FinalColorRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID inputs[3], textures[2], framebuffer, pipeline, uniform_set, parameters;
	Vector2i size, lut_size;
	RID keep(RID p_rid);
	static void _bind_methods();
public:
	bool configure(RenderingDevice *p_device, RID p_hdr, RID p_bloom, RID p_lut);
	bool render(Vector4 p_controls, Vector4 p_vignette_center, Vector4 p_vignette_shape, Vector4 p_vignette_color, Vector4 p_bloom_tint_remove, Vector4 p_threshold, float p_lut_exposure);
	RID get_texture(int p_index) const;
	void release();
	~FinalColorRD();
};
