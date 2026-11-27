#pragma once
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// Deferred static-environment variant: main light, volume SH, directional
// capsule attenuation and reflection probes. No capture/file dependencies.
// Invoke on the RD owning thread; framebuffer and sampled textures are borrowed.
class EnvironmentDeferredPassRD : public RefCounted {
	GDCLASS(EnvironmentDeferredPassRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	Vector<RID> owned, buffers, samplers, bound_textures;
	RID shader, uniforms, pipeline;
	Vector2i viewport_size;
	RenderingDevice::FramebufferFormatID framebuffer_format = -1;
	RID keep(RID p_rid);
	static void _bind_methods();
public:
	bool initialize(RenderingDevice *p_device, const TypedArray<PackedByteArray> &p_parameters);
	bool draw(RID p_framebuffer, const TypedArray<RID> &p_textures, int p_control = 0);
	bool update_view(const PackedByteArray &p_environment, const PackedByteArray &p_light);
	void release();
	~EnvironmentDeferredPassRD();
};
