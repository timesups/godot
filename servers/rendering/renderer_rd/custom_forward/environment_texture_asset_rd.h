#pragma once
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// Lossless DX10 DDS upload for static environment assets. No file or capture
// knowledge. The returned texture is borrowed and invalidated by release/load.
class EnvironmentTextureAssetRD : public RefCounted {
	GDCLASS(EnvironmentTextureAssetRD, RefCounted);
	RenderingDevice *device = nullptr;
	ObjectID device_id;
	RID texture;
	static void _bind_methods();

public:
	bool load_dds(RenderingDevice *p_device, const PackedByteArray &p_bytes);
	RID get_texture() const { return texture; }
	void release();
	~EnvironmentTextureAssetRD();
};
