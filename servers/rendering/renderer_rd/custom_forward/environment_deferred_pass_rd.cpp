#include "environment_deferred_pass_rd.h"
#include "environment_deferred_shader.h"
#include "core/object/class_db.h"
#include "core/io/marshalls.h"
using RD = RenderingDevice;

void EnvironmentDeferredPassRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("initialize", "device", "parameters"), &EnvironmentDeferredPassRD::initialize);
	ClassDB::bind_method(D_METHOD("draw", "framebuffer", "textures", "control"), &EnvironmentDeferredPassRD::draw, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("release"), &EnvironmentDeferredPassRD::release);
	ClassDB::bind_method(D_METHOD("update_view", "environment", "light"), &EnvironmentDeferredPassRD::update_view);
}
bool EnvironmentDeferredPassRD::update_view(const PackedByteArray &p_environment, const PackedByteArray &p_light) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || buffers.size() != 5, false);
	ERR_FAIL_COND_V(p_environment.size() != 384 || p_light.size() != 80, false);
	const float width = decode_float(p_environment.ptr() + 208), height = decode_float(p_environment.ptr() + 212);
	ERR_FAIL_COND_V(!Math::is_finite(width) || !Math::is_finite(height) || width < 1 || height < 1 || width > 65536 || height > 65536, false);
	ERR_FAIL_COND_V(decode_float(p_environment.ptr() + 364) <= 0, false);
	viewport_size = Vector2i(width, height);
	device->buffer_update(buffers[0], 0, 80, p_light.ptr());
	device->buffer_update(buffers[2], 0, 384, p_environment.ptr());
	return true;
}
RID EnvironmentDeferredPassRD::keep(RID p_rid) { if (p_rid.is_valid()) { owned.push_back(p_rid); } return p_rid; }
void EnvironmentDeferredPassRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device) {
		if (uniforms.is_valid() && device->uniform_set_is_valid(uniforms)) { device->free_rid(uniforms); }
		if (pipeline.is_valid()) { device->free_rid(pipeline); }
		for (int i = owned.size() - 1; i >= 0; i--) { device->free_rid(owned[i]); }
	}
	owned.clear(); buffers.clear(); samplers.clear(); bound_textures.clear();
	shader = RID(); uniforms = RID(); pipeline = RID(); framebuffer_format = -1; device = nullptr; device_id = ObjectID();
}
EnvironmentDeferredPassRD::~EnvironmentDeferredPassRD() { release(); }
bool EnvironmentDeferredPassRD::initialize(RD *p_device, const TypedArray<PackedByteArray> &p_parameters) {
	release(); ERR_FAIL_NULL_V(p_device, false); ERR_FAIL_COND_V(p_parameters.size() != 5, false);
	const int sizes[] = { 80, 64, 384, 4160 };
	for (int i = 0; i < 4; i++) { PackedByteArray data = p_parameters[i]; ERR_FAIL_COND_V(data.size() != sizes[i], false); }
	PackedByteArray mask_data = p_parameters[4]; ERR_FAIL_COND_V(mask_data.is_empty() || mask_data.size() % 4 != 0, false);
	PackedByteArray environment = p_parameters[2], probes = p_parameters[3];
	const float width = decode_float(environment.ptr() + 208), height = decode_float(environment.ptr() + 212);
	ERR_FAIL_COND_V(!Math::is_finite(width) || !Math::is_finite(height) || width < 1 || height < 1 || width > 65536 || height > 65536 || Math::floor(width) != width || Math::floor(height) != height, false);
	viewport_size = Vector2i(int(width), int(height));
	const float conservative = decode_float(environment.ptr() + 364);
	ERR_FAIL_COND_V(!Math::is_finite(conservative), false);
	if (conservative <= 0) {
		const float columns = decode_float(probes.ptr()), rows = decode_float(probes.ptr() + 4), tile_scale = decode_float(probes.ptr() + 12);
		const float slices = decode_float(probes.ptr() + 16);
		ERR_FAIL_COND_V(!Math::is_finite(width) || !Math::is_finite(height) || !Math::is_finite(columns) || !Math::is_finite(rows) || !Math::is_finite(tile_scale) || !Math::is_finite(slices), false);
		ERR_FAIL_COND_V(width < 1 || height < 1 || width > 65536 || height > 65536 || columns < 1 || rows < 1 || columns > 65536 || rows > 65536 || slices < 1 || slices > 65536 || tile_scale <= 0, false);
		ERR_FAIL_COND_V(Math::floor(columns) != columns || Math::floor(rows) != rows || Math::floor(slices) != slices, false);
		ERR_FAIL_COND_V(Math::floor((width - 1) * tile_scale) >= columns || Math::floor((height - 1) * tile_scale) >= rows, false);
		const int32_t tile_offset = int32_t(decode_uint32(environment.ptr() + 376)), depth_offset = int32_t(decode_uint32(environment.ptr() + 380));
		const int64_t words = mask_data.size() / 4;
		ERR_FAIL_COND_V(tile_offset < 0 || depth_offset < 0 || int64_t(tile_offset) + int64_t(columns) * int64_t(rows) > words || int64_t(depth_offset) + int64_t(slices) > words, false);
	}
	device = p_device; device_id = device->get_instance_id();
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT;
		String error; stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, i == 0 ? environment_deferred_vertex : environment_deferred_fragment, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); } stages.push_back(stage);
	}
	shader = keep(device->shader_create_from_spirv(stages, "Environment deferred lighting"));
	if (shader.is_null()) { release(); return false; }
	for (int i = 0; i < 5; i++) {
		PackedByteArray data = p_parameters[i]; RID buffer = keep(i == 4 ? device->storage_buffer_create(data.size(), data) : device->uniform_buffer_create(data.size(), data));
		if (buffer.is_null()) { release(); return false; } buffers.push_back(buffer);
	}
	for (int i = 0; i < 4; i++) {
		RD::SamplerState state; state.min_filter = state.mag_filter = i == 1 ? RD::SAMPLER_FILTER_NEAREST : RD::SAMPLER_FILTER_LINEAR;
		state.mip_filter = i == 0 ? RD::SAMPLER_FILTER_LINEAR : RD::SAMPLER_FILTER_NEAREST; state.max_lod = 1000;
		state.repeat_u = state.repeat_v = state.repeat_w = i == 2 ? RD::SAMPLER_REPEAT_MODE_REPEAT : RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
		RID sampler = keep(device->sampler_create(state)); if (sampler.is_null()) { release(); return false; } samplers.push_back(sampler);
	}
	return true;
}
bool EnvironmentDeferredPassRD::draw(RID p_framebuffer, const TypedArray<RID> &p_textures, int p_control) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || shader.is_null(), false);
	ERR_FAIL_COND_V(!device->framebuffer_is_valid(p_framebuffer) || p_textures.size() != 17 || p_control < 0 || p_control > 4, false);
	ERR_FAIL_COND_V(device->framebuffer_get_size(p_framebuffer) != Size2(viewport_size), false);
	Vector<RID> textures;
	for (int i = 0; i < 17; i++) { RID texture = p_textures[i]; ERR_FAIL_COND_V(!device->texture_is_valid(texture), false); textures.push_back(texture); }
	if (textures != bound_textures || !device->uniform_set_is_valid(uniforms)) {
		if (uniforms.is_valid() && device->uniform_set_is_valid(uniforms)) { device->free_rid(uniforms); }
		Vector<RD::Uniform> bindings;
		for (int i = 0; i < 4; i++) { RD::Uniform u; u.binding = i; u.uniform_type = RD::UNIFORM_TYPE_SAMPLER; u.append_id(samplers[i]); bindings.push_back(u); }
		const int texture_bindings[] = { 6, 7, 10, 12, 14, 15, 16, 17, 18, 19, 22, 23, 24, 25, 26, 27, 28 };
		for (int i = 0; i < 17; i++) { RD::Uniform u; u.binding = texture_bindings[i]; u.uniform_type = RD::UNIFORM_TYPE_TEXTURE; u.append_id(textures[i]); bindings.push_back(u); }
		const int buffer_bindings[] = { 29, 31, 33, 34, 36 };
		for (int i = 0; i < 5; i++) { RD::Uniform u; u.binding = buffer_bindings[i]; u.uniform_type = i == 4 ? RD::UNIFORM_TYPE_STORAGE_BUFFER : RD::UNIFORM_TYPE_UNIFORM_BUFFER; u.append_id(buffers[i]); bindings.push_back(u); }
		uniforms = device->uniform_set_create(bindings, shader, 0); ERR_FAIL_COND_V(uniforms.is_null(), false); bound_textures = textures;
	}
	auto format = device->framebuffer_get_format(p_framebuffer);
	if (format != framebuffer_format || pipeline.is_null()) {
		if (pipeline.is_valid()) { device->free_rid(pipeline); pipeline = RID(); }
		RD::PipelineRasterizationState raster; raster.cull_mode = RD::POLYGON_CULL_DISABLED;
		RD::PipelineDepthStencilState ds; ds.enable_depth_test = true; ds.depth_compare_operator = RD::COMPARE_OP_LESS; ds.enable_stencil = true;
		ds.front_op.compare = RD::COMPARE_OP_EQUAL; ds.front_op.compare_mask = 7; ds.front_op.write_mask = 0; ds.front_op.reference = 0; ds.back_op = ds.front_op;
		RD::PipelineColorBlendState blend = RD::PipelineColorBlendState::create_disabled(1);
		auto &attachment = blend.attachments.write[0]; attachment.enable_blend = true;
		attachment.src_color_blend_factor = attachment.src_alpha_blend_factor = RD::BLEND_FACTOR_ONE;
		attachment.dst_color_blend_factor = attachment.dst_alpha_blend_factor = RD::BLEND_FACTOR_SRC_ALPHA;
		pipeline = device->render_pipeline_create(shader, format, -1, RD::RENDER_PRIMITIVE_TRIANGLES, raster, RD::PipelineMultisampleState(), ds, blend);
		ERR_FAIL_COND_V(pipeline.is_null(), false); framebuffer_format = format;
	}
	auto list = device->draw_list_begin(p_framebuffer); device->draw_list_bind_render_pipeline(list, pipeline); device->draw_list_bind_uniform_set(list, uniforms, 0);
	uint32_t control = p_control; device->draw_list_set_push_constant(list, &control, sizeof(control)); device->draw_list_draw(list, false, 1, 3); device->draw_list_end();
	return true;
}
