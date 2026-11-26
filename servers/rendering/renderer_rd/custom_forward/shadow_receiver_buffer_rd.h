#pragma once
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// Viewport-sized shadow receiver attachments. No renderer-global resources owned.
class ShadowReceiverBufferRD : public RefCounted {
	GDCLASS(ShadowReceiverBufferRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned;
	Vector<RID> textures;
	RID framebuffer;
	RID viewport_framebuffer, viewport_depth;
	RID keep(RID p_rid);
	static void _bind_methods();
public:
	bool configure(RenderingDevice *p_device, Vector2i p_size, bool p_local);
	RID get_texture(int p_index) const;
	RID get_framebuffer() const { return framebuffer; }
	RID get_depth_framebuffer(RID p_depth);
	void release();
	~ShadowReceiverBufferRD();
};
