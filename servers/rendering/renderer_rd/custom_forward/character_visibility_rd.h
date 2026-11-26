#pragma once
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// Character-only visibility filtering. Inputs and outputs are borrowed;
// shader, sampler, compute pipeline and bindings are owned by this pass.
class CharacterVisibilityRD : public RefCounted {
	GDCLASS(CharacterVisibilityRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	RID pipeline, bindings;
	Vector2i size;
	RID keep(RID p_rid);
	static void _bind_methods();
public:
	bool configure(RenderingDevice *p_device, RID p_scene, const TypedArray<RID> &p_textures);
	bool draw();
	void release();
	~CharacterVisibilityRD();
};
