#include "capsule_occlusion_rd.h"
#include "capsule_occlusion_shaders.h"
#include "core/object/class_db.h"
#include "core/io/marshalls.h"

using RD = RenderingDevice;

void CapsuleOcclusionRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("initialize", "device", "vertices", "indices"), &CapsuleOcclusionRD::initialize);
	ClassDB::bind_method(D_METHOD("draw", "framebuffer", "parameters", "maps", "capsule_count"), &CapsuleOcclusionRD::draw);
	ClassDB::bind_method(D_METHOD("release"), &CapsuleOcclusionRD::release);
	ClassDB::bind_method(D_METHOD("render", "parameters", "maps", "capsule_count"), &CapsuleOcclusionRD::render);
	ClassDB::bind_method(D_METHOD("get_texture"), &CapsuleOcclusionRD::get_texture);
	ClassDB::bind_method(D_METHOD("get_depth"), &CapsuleOcclusionRD::get_depth);
}
RID CapsuleOcclusionRD::keep(RID p_rid) {
	if (p_rid.is_valid()) { owned.push_back(p_rid); }
	return p_rid;
}
void CapsuleOcclusionRD::release() {
	release_screen();
	if (device && ObjectDB::get_instance(device_id) == device) {
		if (maps_set.is_valid() && device->uniform_set_is_valid(maps_set)) { device->free_rid(maps_set); }
		if (pipeline.is_valid()) { device->free_rid(pipeline); }
		for (int i = owned.size() - 1; i >= 0; i--) { device->free_rid(owned[i]); }
	}
	owned.clear(); bound_maps.clear();
	maps_set = RID(); pipeline = RID(); shader = RID();
	device = nullptr; device_id = ObjectID(); framebuffer_format = -1;
}
void CapsuleOcclusionRD::release_screen() {
	if (device && ObjectDB::get_instance(device_id) == device) {
		if (depth_set.is_valid() && device->uniform_set_is_valid(depth_set)) { device->free_rid(depth_set); }
		for (int i = screen_owned.size() - 1; i >= 0; i--) { device->free_rid(screen_owned[i]); }
	}
	screen_owned.clear(); depth_set = RID(); depth_pipeline = RID(); depth_shader = RID();
	coefficients = RID(); half_depth = RID(); framebuffer = RID(); sampled_depth = RID(); screen_size = Vector2i();
}
CapsuleOcclusionRD::~CapsuleOcclusionRD() { release(); }

bool CapsuleOcclusionRD::initialize(RD *p_device, const PackedByteArray &p_vertices, const PackedByteArray &p_indices) {
	release();
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(p_vertices.is_empty() || p_vertices.size() % 16 != 0 || p_indices.is_empty() || p_indices.size() % 6 != 0, false);
	uint32_t count = p_vertices.size() / 16;
	for (int i = 0; i < p_indices.size(); i += 2) { ERR_FAIL_COND_V(decode_uint16(p_indices.ptr() + i) >= count, false); }
	device = p_device; device_id = p_device->get_instance_id();
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage;
		stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT;
		String error;
		stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, i == 0 ? capsule_occlusion_vertex : capsule_occlusion_fragment, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); }
		stages.push_back(stage);
	}
	shader = keep(device->shader_create_from_spirv(stages, "Capsule directional occlusion"));
	ERR_FAIL_COND_V(shader.is_null(), false);
	RID vb = keep(device->vertex_buffer_create(p_vertices.size(), p_vertices));
	Vector<RD::VertexAttribute> attributes;
	RD::VertexAttribute a; a.location = 0; a.offset = 0; a.format = RD::DATA_FORMAT_R32G32B32_SFLOAT; a.stride = 16; attributes.push_back(a);
	vertex_format = device->vertex_format_create(attributes);
	Vector<RID> buffers; buffers.push_back(vb);
	vertices = keep(device->vertex_array_create(count, vertex_format, buffers));
	RID ib = keep(device->index_buffer_create(p_indices.size() / 2, RD::INDEX_BUFFER_FORMAT_UINT16, p_indices));
	indices = keep(device->index_array_create(ib, 0, p_indices.size() / 2));
	parameters = keep(device->uniform_buffer_create(6336));
	Vector<RD::Uniform> uniforms;
	RD::Uniform u; u.binding = 0; u.uniform_type = RD::UNIFORM_TYPE_UNIFORM_BUFFER; u.append_id(parameters); uniforms.push_back(u);
	globals = keep(device->uniform_set_create(uniforms, shader, 0));
	RD::SamplerState s; s.repeat_u = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE; s.repeat_v = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE; s.max_lod = 1000;
	point_sampler = keep(device->sampler_create(s));
	s.min_filter = RD::SAMPLER_FILTER_LINEAR; s.mag_filter = RD::SAMPLER_FILTER_LINEAR;
	linear_sampler = keep(device->sampler_create(s));
	return vertices.is_valid() && indices.is_valid() && globals.is_valid() && point_sampler.is_valid() && linear_sampler.is_valid();
}

bool CapsuleOcclusionRD::draw(RID p_framebuffer, const PackedByteArray &p_parameters, const TypedArray<RID> &p_maps, int p_capsule_count) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || shader.is_null(), false);
	ERR_FAIL_COND_V(p_parameters.size() != 6336 || p_capsule_count < 0 || p_capsule_count > 128, false);
	ERR_FAIL_COND_V(!device->framebuffer_is_valid(p_framebuffer) || p_maps.size() != 3, false);
	Vector<RID> next;
	for (int i = 0; i < 3; i++) { RID map = p_maps[i]; ERR_FAIL_COND_V(!device->texture_is_valid(map), false); next.push_back(map); }
	if (next != bound_maps || !device->uniform_set_is_valid(maps_set)) {
		if (maps_set.is_valid() && device->uniform_set_is_valid(maps_set)) { device->free_rid(maps_set); }
		Vector<RD::Uniform> maps;
		for (int i = 0; i < 5; i++) {
			RD::Uniform u; u.binding = i; u.uniform_type = i < 3 ? RD::UNIFORM_TYPE_TEXTURE : RD::UNIFORM_TYPE_SAMPLER;
			u.append_id(i < 3 ? next[i] : i == 3 ? point_sampler : linear_sampler); maps.push_back(u);
		}
		maps_set = device->uniform_set_create(maps, shader, 1); bound_maps = next;
		ERR_FAIL_COND_V(maps_set.is_null(), false);
	}
	auto format = device->framebuffer_get_format(p_framebuffer);
	if (format != framebuffer_format || pipeline.is_null()) {
		if (pipeline.is_valid()) { device->free_rid(pipeline); pipeline = RID(); }
		RD::PipelineRasterizationState raster; raster.front_face = RD::POLYGON_FRONT_FACE_COUNTER_CLOCKWISE; raster.cull_mode = RD::POLYGON_CULL_FRONT;
		RD::PipelineDepthStencilState ds; ds.enable_depth_test = true; ds.enable_depth_write = false; ds.depth_compare_operator = RD::COMPARE_OP_LESS; ds.enable_stencil = true;
		ds.front_op.fail = RD::STENCIL_OP_KEEP; ds.front_op.depth_fail = RD::STENCIL_OP_KEEP; ds.front_op.pass = RD::STENCIL_OP_KEEP;
		ds.front_op.compare = RD::COMPARE_OP_NOT_EQUAL; ds.front_op.reference = 4; ds.front_op.compare_mask = 7; ds.front_op.write_mask = 0; ds.back_op = ds.front_op;
		RD::PipelineColorBlendState blend = RD::PipelineColorBlendState::create_disabled(1);
		blend.attachments.write[0].enable_blend = true;
		blend.attachments.write[0].src_color_blend_factor = RD::BLEND_FACTOR_ONE; blend.attachments.write[0].dst_color_blend_factor = RD::BLEND_FACTOR_ONE;
		blend.attachments.write[0].src_alpha_blend_factor = RD::BLEND_FACTOR_ONE; blend.attachments.write[0].dst_alpha_blend_factor = RD::BLEND_FACTOR_ONE;
		pipeline = device->render_pipeline_create(shader, format, vertex_format, RD::RENDER_PRIMITIVE_TRIANGLES, raster, RD::PipelineMultisampleState(), ds, blend);
		ERR_FAIL_COND_V(pipeline.is_null(), false); framebuffer_format = format;
	}
	ERR_FAIL_COND_V(device->buffer_update(parameters, 0, p_parameters.size(), p_parameters.ptr()) != OK, false);
	if (p_capsule_count == 0) { return true; }
	auto list = device->draw_list_begin(p_framebuffer);
	device->draw_list_bind_render_pipeline(list, pipeline); device->draw_list_bind_vertex_array(list, vertices); device->draw_list_bind_index_array(list, indices);
	device->draw_list_bind_uniform_set(list, globals, 0); device->draw_list_bind_uniform_set(list, maps_set, 1);
	device->draw_list_draw(list, true, p_capsule_count); device->draw_list_end();
	return true;
}

bool CapsuleOcclusionRD::render(const PackedByteArray &p_parameters, const TypedArray<RID> &p_maps, int p_capsule_count) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || shader.is_null(), false);
	ERR_FAIL_COND_V(p_parameters.size() != 6336 || p_maps.size() != 3 || p_capsule_count < 0 || p_capsule_count > 128, false);
	for (int i = 0; i < 3; i++) { ERR_FAIL_COND_V(!device->texture_is_valid(p_maps[i]), false); }
	RID depth_input = p_maps[0];
	auto input_format = device->texture_get_format(depth_input);
	auto normal_format = device->texture_get_format(p_maps[1]);
	ERR_FAIL_COND_V(normal_format.width != input_format.width || normal_format.height != input_format.height, false);
	ERR_FAIL_COND_V(input_format.width < 2 || input_format.height < 2, false);
	Vector2i size((input_format.width + 1) / 2, (input_format.height + 1) / 2);
	if (size != screen_size || framebuffer.is_null()) {
		release_screen();
		auto own = [&](RID p_rid) { if (p_rid.is_valid()) { screen_owned.push_back(p_rid); } return p_rid; };
		RD::TextureFormat tf; tf.width = size.x; tf.height = size.y; tf.format = RD::DATA_FORMAT_R16G16B16A16_SFLOAT;
		tf.usage_bits = RD::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
		coefficients = own(device->texture_create(tf, RD::TextureView()));
		tf.format = RD::DATA_FORMAT_D32_SFLOAT_S8_UINT;
		tf.usage_bits = RD::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
		half_depth = own(device->texture_create(tf, RD::TextureView()));
		Vector<RID> attachments; attachments.push_back(coefficients); attachments.push_back(half_depth);
		framebuffer = own(device->framebuffer_create(attachments));
		ERR_FAIL_COND_V(framebuffer.is_null(), false);
		Vector<RD::ShaderStageSPIRVData> stages;
		const char *sources[] = {
			"#version 450\nlayout(location=0)out vec2 uv;void main(){vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);uv=p;gl_Position=vec4(p*2.0-1.0,0.0,1.0);}",
			"#version 450\nlayout(location=0)in vec2 uv;layout(set=0,binding=0)uniform sampler2D depth_texture;layout(location=0)out vec4 unused_color;void main(){vec4 z=textureGather(depth_texture,uv);gl_FragDepth=min(min(z.x,z.y),min(z.z,z.w));unused_color=vec4(0.0);}"
		};
		for (int i = 0; i < 2; i++) {
			RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT; String error;
			stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, sources[i], RD::SHADER_LANGUAGE_GLSL, &error);
			if (!error.is_empty() || stage.spirv.is_empty()) { release_screen(); ERR_FAIL_V_MSG(false, error); } stages.push_back(stage);
		}
		depth_shader = own(device->shader_create_from_spirv(stages, "Capsule receiver depth"));
		RD::PipelineDepthStencilState ds; ds.enable_depth_test = true; ds.enable_depth_write = true; ds.depth_compare_operator = RD::COMPARE_OP_ALWAYS;
		RD::PipelineRasterizationState raster; raster.cull_mode = RD::POLYGON_CULL_DISABLED;
		auto blend = RD::PipelineColorBlendState::create_disabled(1);
		blend.attachments.write[0].write_r = false; blend.attachments.write[0].write_g = false; blend.attachments.write[0].write_b = false; blend.attachments.write[0].write_a = false;
		depth_pipeline = own(device->render_pipeline_create(depth_shader, device->framebuffer_get_format(framebuffer), -1, RD::RENDER_PRIMITIVE_TRIANGLES, raster, RD::PipelineMultisampleState(), ds, blend));
		ERR_FAIL_COND_V(depth_pipeline.is_null(), false); screen_size = size;
	}
	if (depth_input != sampled_depth || !device->uniform_set_is_valid(depth_set)) {
		if (depth_set.is_valid() && device->uniform_set_is_valid(depth_set)) { device->free_rid(depth_set); }
		Vector<RD::Uniform> uniforms; RD::Uniform u; u.binding = 0; u.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
		u.append_id(point_sampler); u.append_id(depth_input); uniforms.push_back(u);
		depth_set = device->uniform_set_create(uniforms, depth_shader, 0); sampled_depth = depth_input;
		ERR_FAIL_COND_V(depth_set.is_null(), false);
	}
	Vector<Color> clear; clear.push_back(Color(0, 0, 0, 0));
	auto list = device->draw_list_begin(framebuffer, RD::DRAW_CLEAR_COLOR_ALL | RD::DRAW_CLEAR_DEPTH | RD::DRAW_CLEAR_STENCIL, clear, 0.0f, 0);
	device->draw_list_bind_render_pipeline(list, depth_pipeline); device->draw_list_bind_uniform_set(list, depth_set, 0);
	device->draw_list_draw(list, false, 1, 3); device->draw_list_end();
	PackedByteArray params = p_parameters;
	encode_float(1.0f / size.x, params.ptrw() + 168); encode_float(1.0f / size.y, params.ptrw() + 172);
	return draw(framebuffer, params, p_maps, p_capsule_count);
}
