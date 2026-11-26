#include "spatial_bloom_rd.h"
#include "spatial_bloom_shader.h"
#include "core/object/class_db.h"
#include "core/io/marshalls.h"

using RD = RenderingDevice;
void SpatialBloomRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("configure", "device", "color"), &SpatialBloomRD::configure);
	ClassDB::bind_method(D_METHOD("render", "threshold", "exposure", "scatter"), &SpatialBloomRD::render);
	ClassDB::bind_method(D_METHOD("get_texture", "index"), &SpatialBloomRD::get_texture);
	ClassDB::bind_method(D_METHOD("release"), &SpatialBloomRD::release);
}
RID SpatialBloomRD::keep(RID p_rid) { if (p_rid.is_valid()) { owned.push_back(p_rid); } return p_rid; }
void SpatialBloomRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device) {
		for (int i = owned.size() - 1; i >= 0; i--) {
			bool invalid_set = false;
			for (RID s : sets) { if (s == owned[i] && !device->uniform_set_is_valid(s)) { invalid_set = true; } }
			if (!invalid_set) { device->free_rid(owned[i]); }
		}
	}
	owned.clear(); device = nullptr; device_id = ObjectID(); input = RID();
	for (RID &r : textures) { r = RID(); }
	for (RID &r : pipelines) { r = RID(); }
	for (RID &r : sets) { r = RID(); }
}
SpatialBloomRD::~SpatialBloomRD() { release(); }
RID SpatialBloomRD::get_texture(int p_index) const { ERR_FAIL_INDEX_V(p_index, 17, RID()); return textures[p_index]; }
bool SpatialBloomRD::configure(RD *p_device, RID p_color) {
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(!p_device->texture_is_valid(p_color), false);
	auto c = p_device->texture_get_format(p_color);
	ERR_FAIL_COND_V(c.width == 0 || c.height == 0 || c.texture_type != RD::TEXTURE_TYPE_2D || c.samples != RD::TEXTURE_SAMPLES_1, false);
	ERR_FAIL_COND_V(c.format != RD::DATA_FORMAT_B10G11R11_UFLOAT_PACK32 && c.format != RD::DATA_FORMAT_R16G16B16A16_SFLOAT, false);
	ERR_FAIL_COND_V(!(c.usage_bits & RD::TEXTURE_USAGE_SAMPLING_BIT), false);
	if (device == p_device && ObjectDB::get_instance(device_id) == device && input == p_color && device->uniform_set_is_valid(sets[0])) { return true; }
	release(); device = p_device; device_id = device->get_instance_id(); input = p_color;
	RD::SamplerState sampler; sampler.repeat_u = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE; sampler.repeat_v = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
	sampler.min_filter = RD::SAMPLER_FILTER_LINEAR; sampler.mag_filter = RD::SAMPLER_FILTER_LINEAR;
	RID linear = keep(device->sampler_create(sampler));
	RID shaders[3];
	for (int i = 0; i < 3; i++) {
		String source = spatial_bloom_shader;
		if (i < 2) { source = source.replace("#version 450", i == 0 ? "#version 450\n#define MODE_PREFILTER" : "#version 450\n#define MODE_DOWNSAMPLE"); }
		String error; RD::ShaderStageSPIRVData stage; stage.shader_stage = RD::SHADER_STAGE_COMPUTE;
		stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, source, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); }
		Vector<RD::ShaderStageSPIRVData> stages; stages.push_back(stage);
		shaders[i] = keep(device->shader_create_from_spirv(stages, "Spatial bloom"));
		pipelines[i] = keep(device->compute_pipeline_create(shaders[i]));
		if (pipelines[i].is_null()) { release(); return false; }
	}
	for (int i = 0; i < 17; i++) {
		int level = i < 9 ? i : 16 - i;
		if (i < 9) { int divisor = 1 << (i + 1); sizes[i] = Vector2i(MAX(1, (c.width + divisor / 2) / divisor), MAX(1, (c.height + divisor / 2) / divisor)); }
		RD::TextureFormat f; f.width = sizes[level].x; f.height = sizes[level].y; f.format = RD::DATA_FORMAT_B10G11R11_UFLOAT_PACK32;
		f.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
		textures[i] = keep(device->texture_create(f, RD::TextureView())); if (textures[i].is_null()) { release(); return false; }
		Vector<RD::Uniform> u;
		auto sample = [&](int binding, RID texture) { RD::Uniform v; v.binding = binding; v.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; v.append_id(linear); v.append_id(texture); u.push_back(v); };
		sample(0, i == 0 ? input : textures[i - 1]); sample(1, i < 9 ? input : textures[level]);
		RD::Uniform v; v.binding = 2; v.uniform_type = RD::UNIFORM_TYPE_IMAGE; v.append_id(textures[i]); u.push_back(v);
		sets[i] = keep(device->uniform_set_create(u, shaders[i == 0 ? 0 : i < 9 ? 1 : 2], 0));
		if (sets[i].is_null()) { release(); return false; }
	}
	return true;
}
bool SpatialBloomRD::render(Vector4 p_threshold, float p_exposure, float p_scatter) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device, false);
	ERR_FAIL_COND_V(!p_threshold.is_finite() || !Math::is_finite(p_exposure) || !Math::is_finite(p_scatter) || p_exposure < 0 || p_scatter < 0 || p_scatter > 1, false);
	for (RID s : sets) { ERR_FAIL_COND_V(!device->uniform_set_is_valid(s), false); }
	for (int i = 0; i < 17; i++) {
		Vector2i size = sizes[i < 9 ? i : 16 - i];
		float values[12] = { float(size.x), float(size.y), 1.0f / size.x, 1.0f / size.y, float(p_threshold.x), float(p_threshold.y), float(p_threshold.z), float(p_threshold.w), p_exposure, p_scatter, 1.0f, 0.0f };
		uint8_t push[48]; for (int j = 0; j < 12; j++) { encode_float(values[j], push + j * 4); }
		auto list = device->compute_list_begin(); device->compute_list_bind_compute_pipeline(list, pipelines[i == 0 ? 0 : i < 9 ? 1 : 2]); device->compute_list_bind_uniform_set(list, sets[i], 0);
		device->compute_list_set_push_constant(list, push, 48); device->compute_list_dispatch(list, (size.x + 7) / 8, (size.y + 7) / 8, 1); device->compute_list_end();
	}
	return true;
}
