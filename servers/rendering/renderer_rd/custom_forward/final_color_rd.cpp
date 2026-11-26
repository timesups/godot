#include "final_color_rd.h"
#include "final_color_shaders.h"
#include "core/object/class_db.h"
#include "core/io/marshalls.h"
using RD = RenderingDevice;
void FinalColorRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("configure", "device", "hdr", "bloom", "lut"), &FinalColorRD::configure);
	ClassDB::bind_method(D_METHOD("render", "controls", "vignette_center", "vignette_shape", "vignette_color", "bloom_tint_remove", "threshold", "lut_exposure"), &FinalColorRD::render);
	ClassDB::bind_method(D_METHOD("get_texture", "index"), &FinalColorRD::get_texture);
	ClassDB::bind_method(D_METHOD("release"), &FinalColorRD::release);
}
RID FinalColorRD::keep(RID p_rid) { if (p_rid.is_valid()) { owned.push_back(p_rid); } return p_rid; }
void FinalColorRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device) {
		for (int i = owned.size() - 1; i >= 0; i--) {
			if (owned[i] == uniform_set && !device->uniform_set_is_valid(uniform_set)) { continue; }
			device->free_rid(owned[i]);
		}
	}
	owned.clear(); device = nullptr; device_id = ObjectID();
	for (RID &r : inputs) { r = RID(); }
	for (RID &r : textures) { r = RID(); }
	framebuffer = pipeline = uniform_set = parameters = RID();
}
FinalColorRD::~FinalColorRD() { release(); }
RID FinalColorRD::get_texture(int p_index) const { ERR_FAIL_INDEX_V(p_index, 2, RID()); return textures[p_index]; }
bool FinalColorRD::configure(RD *p_device, RID p_hdr, RID p_bloom, RID p_lut) {
	ERR_FAIL_NULL_V(p_device, false);
	for (RID r : { p_hdr, p_bloom, p_lut }) { ERR_FAIL_COND_V(!p_device->texture_is_valid(r), false); }
	auto c = p_device->texture_get_format(p_hdr), b = p_device->texture_get_format(p_bloom), l = p_device->texture_get_format(p_lut);
	for (const RD::TextureFormat &f : { c, b, l }) { ERR_FAIL_COND_V(f.texture_type != RD::TEXTURE_TYPE_2D || f.samples != RD::TEXTURE_SAMPLES_1 || !(f.usage_bits & RD::TEXTURE_USAGE_SAMPLING_BIT) || f.width == 0 || f.height == 0, false); }
	ERR_FAIL_COND_V(c.format != RD::DATA_FORMAT_B10G11R11_UFLOAT_PACK32 && c.format != RD::DATA_FORMAT_R16G16B16A16_SFLOAT, false);
	ERR_FAIL_COND_V(b.format != RD::DATA_FORMAT_B10G11R11_UFLOAT_PACK32 || b.width != (c.width + 1) / 2 || b.height != (c.height + 1) / 2, false);
	ERR_FAIL_COND_V(l.format != RD::DATA_FORMAT_R16G16B16A16_SFLOAT || l.height < 2 || l.width != l.height * l.height, false);
	if (device == p_device && ObjectDB::get_instance(device_id) == device && inputs[0] == p_hdr && inputs[1] == p_bloom && inputs[2] == p_lut && device->uniform_set_is_valid(uniform_set)) { return true; }
	release(); device = p_device; device_id = device->get_instance_id(); inputs[0] = p_hdr; inputs[1] = p_bloom; inputs[2] = p_lut;
	size = Vector2i(c.width, c.height); lut_size = Vector2i(l.width, l.height);
	RD::SamplerState sampler; sampler.repeat_u = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE; sampler.repeat_v = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE; sampler.min_filter = RD::SAMPLER_FILTER_LINEAR; sampler.mag_filter = RD::SAMPLER_FILTER_LINEAR;
	RID linear = keep(device->sampler_create(sampler));
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		String error; RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT;
		stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, i == 0 ? final_color_vertex : final_color_fragment, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); } stages.push_back(stage);
	}
	RID shader = keep(device->shader_create_from_spirv(stages, "Final spatial color"));
	for (int i = 0; i < 2; i++) {
		RD::TextureFormat f; f.width = size.x; f.height = size.y; f.format = RD::DATA_FORMAT_R8G8B8A8_UNORM;
		f.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
		textures[i] = keep(device->texture_create(f, RD::TextureView())); if (textures[i].is_null()) { release(); return false; }
	}
	Vector<RID> attachments; attachments.push_back(textures[0]); framebuffer = keep(device->framebuffer_create(attachments));
	parameters = keep(device->uniform_buffer_create(144));
	RD::PipelineRasterizationState raster; raster.cull_mode = RD::POLYGON_CULL_DISABLED;
	RD::PipelineColorBlendState blend; blend.attachments.push_back(RD::PipelineColorBlendState::Attachment());
	pipeline = keep(device->render_pipeline_create(shader, device->framebuffer_get_format(framebuffer), RD::INVALID_ID, RD::RENDER_PRIMITIVE_TRIANGLES, raster, RD::PipelineMultisampleState(), RD::PipelineDepthStencilState(), blend));
	Vector<RD::Uniform> uniforms;
	for (int i = 0; i < 3; i++) { RD::Uniform u; u.binding = i; u.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; u.append_id(linear); u.append_id(inputs[i]); uniforms.push_back(u); }
	RD::Uniform image; image.binding = 4; image.uniform_type = RD::UNIFORM_TYPE_IMAGE; image.append_id(textures[1]); uniforms.push_back(image);
	RD::Uniform buffer; buffer.binding = 5; buffer.uniform_type = RD::UNIFORM_TYPE_UNIFORM_BUFFER; buffer.append_id(parameters); uniforms.push_back(buffer);
	uniform_set = keep(device->uniform_set_create(uniforms, shader, 0));
	if (pipeline.is_null() || uniform_set.is_null()) { release(); return false; } return true;
}
bool FinalColorRD::render(Vector4 p_controls, Vector4 p_vignette_center, Vector4 p_vignette_shape, Vector4 p_vignette_color, Vector4 p_bloom_tint_remove, Vector4 p_threshold, float p_lut_exposure) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || !device->uniform_set_is_valid(uniform_set), false);
	Vector4 rows[9] = { Vector4(size.x, size.y, 1.0f / size.x, 1.0f / size.y), p_controls, p_vignette_center, p_vignette_shape, p_vignette_color, Vector4(1.0f / lut_size.x, 1.0f / lut_size.y, lut_size.y - 1, p_lut_exposure), Vector4(0, 0, p_bloom_tint_remove.w, 0), p_threshold, Vector4(p_bloom_tint_remove.x, p_bloom_tint_remove.y, p_bloom_tint_remove.z, 0) };
	uint8_t bytes[144]; for (int i = 0; i < 9; i++) { ERR_FAIL_COND_V(!rows[i].is_finite(), false); for (int j = 0; j < 4; j++) { encode_float(rows[i][j], bytes + i * 16 + j * 4); } }
	device->buffer_update(parameters, 0, 144, bytes);
	Vector<Color> clear; clear.push_back(Color(0, 0, 0, 0));
	auto list = device->draw_list_begin(framebuffer, RD::DRAW_CLEAR_COLOR_ALL, clear);
	device->draw_list_bind_render_pipeline(list, pipeline); device->draw_list_bind_uniform_set(list, uniform_set, 0); device->draw_list_draw(list, false, 1, 3); device->draw_list_end(); return true;
}
