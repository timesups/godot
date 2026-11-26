#include "shadow_receiver_buffer_rd.h"
#include "core/object/class_db.h"

using RD = RenderingDevice;
void ShadowReceiverBufferRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("configure", "device", "size", "local"), &ShadowReceiverBufferRD::configure);
	ClassDB::bind_method(D_METHOD("get_texture", "index"), &ShadowReceiverBufferRD::get_texture);
	ClassDB::bind_method(D_METHOD("get_framebuffer"), &ShadowReceiverBufferRD::get_framebuffer);
	ClassDB::bind_method(D_METHOD("get_depth_framebuffer", "depth"), &ShadowReceiverBufferRD::get_depth_framebuffer);
	ClassDB::bind_method(D_METHOD("release"), &ShadowReceiverBufferRD::release);
}
RID ShadowReceiverBufferRD::keep(RID p_rid) { if (p_rid.is_valid()) { owned.push_back(p_rid); } return p_rid; }
void ShadowReceiverBufferRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device && device->framebuffer_is_valid(viewport_framebuffer)) { device->free_rid(viewport_framebuffer); }
	viewport_framebuffer = RID(); viewport_depth = RID();
	if (device && ObjectDB::get_instance(device_id) == device) { for (int i = owned.size() - 1; i >= 0; i--) { device->free_rid(owned[i]); } }
	owned.clear(); textures.clear(); framebuffer = RID(); device = nullptr; device_id = ObjectID();
}
ShadowReceiverBufferRD::~ShadowReceiverBufferRD() { release(); }
RID ShadowReceiverBufferRD::get_texture(int p_index) const { ERR_FAIL_INDEX_V(p_index, textures.size(), RID()); return textures[p_index]; }
RID ShadowReceiverBufferRD::get_depth_framebuffer(RID p_depth) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || textures.size() != 4 || !device->texture_is_valid(p_depth), RID());
	auto depth = device->texture_get_format(p_depth); auto normal = device->texture_get_format(textures[2]);
	ERR_FAIL_COND_V(depth.width != normal.width || depth.height != normal.height || depth.format != RD::DATA_FORMAT_D32_SFLOAT_S8_UINT || depth.samples != normal.samples, RID());
	if (viewport_depth != p_depth || !device->framebuffer_is_valid(viewport_framebuffer)) {
		if (device->framebuffer_is_valid(viewport_framebuffer)) { device->free_rid(viewport_framebuffer); }
		Vector<RID> attachments; attachments.push_back(textures[2]); attachments.push_back(p_depth);
		viewport_framebuffer = device->framebuffer_create(attachments); viewport_depth = p_depth;
	}
	return viewport_framebuffer;
}
bool ShadowReceiverBufferRD::configure(RD *p_device, Vector2i p_size, bool p_local) {
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(p_size.x < 1 || p_size.y < 1 || p_size.x > 16384 || p_size.y > 16384, false);
	release(); device = p_device; device_id = device->get_instance_id();
	for (int i = 0; i < (p_local ? 2 : 4); i++) {
		RD::TextureFormat f; f.width = p_size.x; f.height = p_size.y;
		if (p_local) {
			f.format = i == 0 ? RD::DATA_FORMAT_R32G32B32A32_SFLOAT : RD::DATA_FORMAT_D32_SFLOAT;
			f.usage_bits = i == 0 ? RD::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT : RD::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
		} else {
			const RD::DataFormat formats[] = { RD::DATA_FORMAT_R8G8_UNORM, RD::DATA_FORMAT_R32G32B32A32_SFLOAT, RD::DATA_FORMAT_A2B10G10R10_UNORM_PACK32, RD::DATA_FORMAT_D32_SFLOAT_S8_UINT };
			f.format = formats[i]; f.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT;
			if (i < 2) { f.usage_bits |= RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT; }
			else { f.usage_bits |= i == 2 ? RD::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT : RD::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT; }
		}
		RID texture = keep(device->texture_create(f, RD::TextureView()));
		if (texture.is_null()) { release(); return false; } textures.push_back(texture);
	}
	Vector<RID> attachments; attachments.push_back(textures[p_local ? 0 : 2]); attachments.push_back(textures[p_local ? 1 : 3]);
	framebuffer = keep(device->framebuffer_create(attachments));
	if (framebuffer.is_null()) { release(); return false; }
	return true;
}
