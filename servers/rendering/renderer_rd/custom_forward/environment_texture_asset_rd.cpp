#include "environment_texture_asset_rd.h"
#include "core/io/marshalls.h"
#include "core/object/class_db.h"

using RD = RenderingDevice;

void EnvironmentTextureAssetRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("load_dds", "device", "bytes"), &EnvironmentTextureAssetRD::load_dds);
	ClassDB::bind_method(D_METHOD("get_texture"), &EnvironmentTextureAssetRD::get_texture);
	ClassDB::bind_method(D_METHOD("release"), &EnvironmentTextureAssetRD::release);
}

bool EnvironmentTextureAssetRD::load_dds(RD *p_device, const PackedByteArray &p_bytes) {
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(p_bytes.size() < 148, false);
	auto word = [&](int offset) { return decode_uint32(p_bytes.ptr() + offset); };
	ERR_FAIL_COND_V(word(0) != 0x20534444 || word(4) != 124 || word(76) != 32 || word(80) != 4 || word(84) != 0x30315844, false);
	uint32_t dimension = word(132), layers = word(140), mips = word(28);
	ERR_FAIL_COND_V((dimension != 3 && dimension != 4) || word(136) != 0 || word(144) != 0 || layers == 0 || layers > 2048, false);
	RD::TextureFormat format;
	format.width = word(16); format.height = word(12); format.depth = dimension == 4 ? word(24) : 1;
	format.array_layers = layers; format.mipmaps = mips;
	ERR_FAIL_COND_V(format.width == 0 || format.height == 0 || format.depth == 0 || format.width > 16384 || format.height > 16384 || format.depth > 2048 || mips == 0 || mips > 15, false);
	ERR_FAIL_COND_V(dimension == 4 && layers != 1, false);
	uint32_t largest = MAX(format.width, MAX(format.height, format.depth));
	ERR_FAIL_COND_V((uint32_t(1) << (mips - 1)) > largest, false);
	uint32_t bytes_per_pixel = 4;
	uint32_t block_size = 1;
	switch (word(128)) {
		case 10: format.format = RD::DATA_FORMAT_R16G16B16A16_SFLOAT; bytes_per_pixel = 8; break;
		case 26: format.format = RD::DATA_FORMAT_B10G11R11_UFLOAT_PACK32; break;
		case 28: format.format = RD::DATA_FORMAT_R8G8B8A8_UNORM; break;
		case 29: format.format = RD::DATA_FORMAT_R8G8B8A8_SRGB; break;
		case 56: format.format = RD::DATA_FORMAT_R16_UNORM; bytes_per_pixel = 2; break;
		case 98: format.format = RD::DATA_FORMAT_BC7_UNORM_BLOCK; bytes_per_pixel = 16; block_size = 4; break;
		case 99: format.format = RD::DATA_FORMAT_BC7_SRGB_BLOCK; bytes_per_pixel = 16; block_size = 4; break;
		default: ERR_FAIL_V_MSG(false, "Unsupported static environment DDS format");
	}
	format.texture_type = dimension == 4 ? RD::TEXTURE_TYPE_3D : layers > 1 ? RD::TEXTURE_TYPE_2D_ARRAY : RD::TEXTURE_TYPE_2D;
	format.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
	uint64_t layer_size = 0;
	for (uint32_t mip = 0; mip < mips; mip++) {
		layer_size += uint64_t((MAX(1u, format.width >> mip) + block_size - 1) / block_size) * ((MAX(1u, format.height >> mip) + block_size - 1) / block_size) * MAX(1u, format.depth >> mip) * bytes_per_pixel;
	}
	ERR_FAIL_COND_V(layer_size * layers != uint64_t(p_bytes.size() - 148), false);
	Vector<Vector<uint8_t>> data;
	for (uint32_t layer = 0; layer < layers; layer++) {
		Vector<uint8_t> bytes; bytes.resize(layer_size);
		memcpy(bytes.ptrw(), p_bytes.ptr() + 148 + layer * layer_size, layer_size); data.push_back(bytes);
	}
	RID next = p_device->texture_create(format, RD::TextureView(), data);
	ERR_FAIL_COND_V(next.is_null(), false);
	release(); device = p_device; device_id = device->get_instance_id(); texture = next;
	return true;
}

void EnvironmentTextureAssetRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device && texture.is_valid()) { device->free_rid(texture); }
	texture = RID(); device = nullptr; device_id = ObjectID();
}

EnvironmentTextureAssetRD::~EnvironmentTextureAssetRD() { release(); }
