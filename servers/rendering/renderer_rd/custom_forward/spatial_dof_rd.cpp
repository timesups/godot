#include "spatial_dof_rd.h"
#include "spatial_dof_shaders.h"
#include "core/object/class_db.h"
#include "core/io/marshalls.h"

using RD = RenderingDevice;
void SpatialDofRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("configure", "device", "color", "depth"), &SpatialDofRD::configure);
	ClassDB::bind_method(D_METHOD("render", "depth_reconstruction", "far_focus"), &SpatialDofRD::render);
	ClassDB::bind_method(D_METHOD("get_texture", "index"), &SpatialDofRD::get_texture);
	ClassDB::bind_method(D_METHOD("release"), &SpatialDofRD::release);
}
RID SpatialDofRD::keep(RID p_rid) { if (p_rid.is_valid()) { owned.push_back(p_rid); } return p_rid; }
void SpatialDofRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device) {
		for (int i = owned.size() - 1; i >= 0; i--) {
			bool invalid_set = false;
			for (RID s : sets) { if (s == owned[i] && !device->uniform_set_is_valid(s)) { invalid_set = true; } }
			if (!invalid_set) { device->free_rid(owned[i]); }
		}
	}
	owned.clear(); device = nullptr; device_id = ObjectID(); size = Vector2i();
	for (RID &r : inputs) { r = RID(); }
	for (RID &r : textures) { r = RID(); }
	for (RID &r : pipelines) { r = RID(); }
	for (RID &r : sets) { r = RID(); }
}
SpatialDofRD::~SpatialDofRD() { release(); }
RID SpatialDofRD::get_texture(int p_index) const { ERR_FAIL_INDEX_V(p_index, 7, RID()); return textures[p_index]; }
bool SpatialDofRD::configure(RD *p_device, RID p_color, RID p_depth) {
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(!p_device->texture_is_valid(p_color) || !p_device->texture_is_valid(p_depth), false);
	auto c = p_device->texture_get_format(p_color); auto d = p_device->texture_get_format(p_depth);
	ERR_FAIL_COND_V(c.width == 0 || c.height == 0 || c.width != d.width || c.height != d.height, false);
	ERR_FAIL_COND_V(c.texture_type != RD::TEXTURE_TYPE_2D || d.texture_type != RD::TEXTURE_TYPE_2D || c.samples != RD::TEXTURE_SAMPLES_1 || d.samples != RD::TEXTURE_SAMPLES_1, false);
	ERR_FAIL_COND_V(c.format != RD::DATA_FORMAT_B10G11R11_UFLOAT_PACK32 || (d.format != RD::DATA_FORMAT_R32_SFLOAT && d.format != RD::DATA_FORMAT_D32_SFLOAT && d.format != RD::DATA_FORMAT_D32_SFLOAT_S8_UINT), false);
	ERR_FAIL_COND_V(!(c.usage_bits & RD::TEXTURE_USAGE_SAMPLING_BIT) || !(d.usage_bits & RD::TEXTURE_USAGE_SAMPLING_BIT), false);
	if (device == p_device && ObjectDB::get_instance(device_id) == device && inputs[0] == p_color && inputs[1] == p_depth && device->uniform_set_is_valid(sets[0]) && device->uniform_set_is_valid(sets[1]) && device->uniform_set_is_valid(sets[4])) { return true; }
	release(); device = p_device; device_id = device->get_instance_id(); inputs[0] = p_color; inputs[1] = p_depth; size = Vector2i(c.width, c.height);
	RD::SamplerState sampler; sampler.repeat_u = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE; sampler.repeat_v = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
	RID point = keep(device->sampler_create(sampler)); sampler.min_filter = RD::SAMPLER_FILTER_LINEAR; sampler.mag_filter = RD::SAMPLER_FILTER_LINEAR;
	RID linear = keep(device->sampler_create(sampler));
	for (int i = 0; i < 7; i++) {
		RD::TextureFormat f; f.width = (i == 0 || i == 6) ? size.x : (size.x + 1) / 2; f.height = (i == 0 || i == 6) ? size.y : (size.y + 1) / 2;
		f.format = (i == 0 || i == 2) ? RD::DATA_FORMAT_R16G16_SFLOAT : (i == 6 ? RD::DATA_FORMAT_B10G11R11_UFLOAT_PACK32 : RD::DATA_FORMAT_R16G16B16A16_SFLOAT);
		f.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
		textures[i] = keep(device->texture_create(f, RD::TextureView())); if (textures[i].is_null()) { release(); return false; }
	}
	for (int i = 0; i < 5; i++) {
		String source = i == 0 ? spatial_dof_coc : i == 1 ? spatial_dof_down : i == 4 ? spatial_dof_composite : spatial_dof_far;
		if (i == 3) { source = source.replace("#version 450", "#version 450\n#define VERTICAL"); }
		String error; RD::ShaderStageSPIRVData stage; stage.shader_stage = RD::SHADER_STAGE_COMPUTE;
		stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, source, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); }
		Vector<RD::ShaderStageSPIRVData> stages; stages.push_back(stage); RID shader = keep(device->shader_create_from_spirv(stages, "Spatial far depth of field"));
		pipelines[i] = keep(device->compute_pipeline_create(shader)); Vector<RD::Uniform> u;
		auto sample = [&](int binding, RID texture, RID filter) { RD::Uniform v; v.binding = binding; v.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; v.append_id(filter); v.append_id(texture); u.push_back(v); };
		auto image = [&](int binding, RID texture) { RD::Uniform v; v.binding = binding; v.uniform_type = RD::UNIFORM_TYPE_IMAGE; v.append_id(texture); u.push_back(v); };
		if (i == 0) { sample(0, p_depth, point); image(1, textures[0]); }
		if (i == 1) { sample(0, p_color, linear); sample(1, textures[0], point); image(2, textures[1]); image(3, textures[2]); }
		if (i == 2 || i == 3) {
			sample(0, textures[2], point); sample(1, textures[1], linear);
			if (i == 3) { sample(2, textures[3], linear); sample(3, textures[4], linear); }
			image(4, textures[i == 2 ? 3 : 5]); if (i == 2) { image(5, textures[4]); }
		}
		if (i == 4) { sample(0, p_color, linear); sample(1, textures[0], point); sample(2, textures[5], point); image(3, textures[6]); }
		sets[i] = keep(device->uniform_set_create(u, shader, 0));
		if (pipelines[i].is_null() || sets[i].is_null()) { release(); return false; }
	}
	return true;
}
bool SpatialDofRD::render(Vector4 p_depth_reconstruction, Vector3 p_far_focus) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device, false);
	ERR_FAIL_COND_V(!p_depth_reconstruction.is_finite() || !p_far_focus.is_finite() || p_far_focus.z < 0.0, false);
	for (int i = 0; i < 5; i++) { ERR_FAIL_COND_V(!device->uniform_set_is_valid(sets[i]), false); }
	uint8_t push[48] = {}; for (int j = 0; j < 4; j++) { encode_float(p_depth_reconstruction[j], push + j * 4); }
	for (int j = 0; j < 3; j++) { encode_float(p_far_focus[j], push + 32 + j * 4); }
	uint8_t radius[16] = {}; encode_float(p_far_focus.z, radius);
	for (int i = 0; i < 5; i++) {
		auto list = device->compute_list_begin(); device->compute_list_bind_compute_pipeline(list, pipelines[i]); device->compute_list_bind_uniform_set(list, sets[i], 0);
		if (i == 0) { device->compute_list_set_push_constant(list, push, 48); }
		if (i == 2 || i == 3) { device->compute_list_set_push_constant(list, radius, 16); }
		int w = (i == 0 || i == 4) ? size.x : (size.x + 1) / 2, h = (i == 0 || i == 4) ? size.y : (size.y + 1) / 2;
		device->compute_list_dispatch(list, (w + 7) / 8, (h + 7) / 8, 1); device->compute_list_end();
	}
	return true;
}
