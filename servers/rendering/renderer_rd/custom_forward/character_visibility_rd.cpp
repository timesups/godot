#include "character_visibility_rd.h"
#include "character_visibility_shader.h"
#include "core/object/class_db.h"

using RD = RenderingDevice;
void CharacterVisibilityRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("configure", "device", "scene", "textures"), &CharacterVisibilityRD::configure);
	ClassDB::bind_method(D_METHOD("draw"), &CharacterVisibilityRD::draw);
	ClassDB::bind_method(D_METHOD("release"), &CharacterVisibilityRD::release);
}
RID CharacterVisibilityRD::keep(RID p_rid) { if (p_rid.is_valid()) { owned.push_back(p_rid); } return p_rid; }
void CharacterVisibilityRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device) {
		for (int i = owned.size() - 1; i >= 0; i--) {
			if (owned[i] == bindings && !device->uniform_set_is_valid(bindings)) { continue; }
			device->free_rid(owned[i]);
		}
	}
	owned.clear(); pipeline = RID(); bindings = RID(); device = nullptr; device_id = ObjectID(); size = Vector2i();
}
CharacterVisibilityRD::~CharacterVisibilityRD() { release(); }
bool CharacterVisibilityRD::configure(RD *p_device, RID p_scene, const TypedArray<RID> &p_textures) {
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(p_textures.size() != 5, false);
	for (int i = 0; i < 5; i++) { ERR_FAIL_COND_V(!p_device->texture_is_valid(p_textures[i]), false); }
	const RD::DataFormat formats[5] = { RD::DATA_FORMAT_A2B10G10R10_UNORM_PACK32, RD::DATA_FORMAT_D32_SFLOAT_S8_UINT, RD::DATA_FORMAT_D16_UNORM, RD::DATA_FORMAT_R8G8_UNORM, RD::DATA_FORMAT_R32G32B32A32_SFLOAT };
	auto target = p_device->texture_get_format(p_textures[3]);
	ERR_FAIL_COND_V(target.width == 0 || target.height == 0, false);
	for (int i = 0; i < 5; i++) {
		auto f = p_device->texture_get_format(p_textures[i]);
		ERR_FAIL_COND_V(f.texture_type != RD::TEXTURE_TYPE_2D || f.samples != RD::TEXTURE_SAMPLES_1 || f.format != formats[i], false);
		ERR_FAIL_COND_V(i != 2 && (f.width != target.width || f.height != target.height), false);
		ERR_FAIL_COND_V(!(f.usage_bits & (i < 3 ? RD::TEXTURE_USAGE_SAMPLING_BIT : RD::TEXTURE_USAGE_STORAGE_BIT)), false);
	}
	release(); device = p_device; device_id = device->get_instance_id(); size = Vector2i(target.width, target.height);
	String error; RD::ShaderStageSPIRVData stage; stage.shader_stage = RD::SHADER_STAGE_COMPUTE;
	stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, character_visibility_compute, RD::SHADER_LANGUAGE_GLSL, &error);
	if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); }
	Vector<RD::ShaderStageSPIRVData> stages; stages.push_back(stage);
	RID shader = keep(device->shader_create_from_spirv(stages, "Character visibility"));
	RID sampler = keep(device->sampler_create(RD::SamplerState()));
	pipeline = keep(device->compute_pipeline_create(shader));
	Vector<RD::Uniform> uniforms;
	for (int i = 0; i < 6; i++) {
		RD::Uniform u; u.binding = i;
		if (i == 2) { u.uniform_type = RD::UNIFORM_TYPE_STORAGE_BUFFER; u.append_id(p_scene); }
		else {
			int index = i < 2 ? i : i - 1;
			u.uniform_type = i < 4 ? RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE : RD::UNIFORM_TYPE_IMAGE;
			if (i < 4) { u.append_id(sampler); } u.append_id(p_textures[index]);
		}
		uniforms.push_back(u);
	}
	bindings = keep(device->uniform_set_create(uniforms, shader, 0));
	if (pipeline.is_null() || bindings.is_null()) { release(); return false; }
	return true;
}
bool CharacterVisibilityRD::draw() {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || pipeline.is_null() || !device->uniform_set_is_valid(bindings), false);
	auto list = device->compute_list_begin();
	device->compute_list_bind_compute_pipeline(list, pipeline);
	device->compute_list_bind_uniform_set(list, bindings, 0);
	device->compute_list_dispatch(list, (size.x + 7) / 8, (size.y + 7) / 8, 1);
	device->compute_list_end(); return true;
}
