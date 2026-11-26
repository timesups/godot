#include "translucent_surface_rd.h"
#include "translucent_shaders.h"
#include "core/object/class_db.h"
#include "core/io/marshalls.h"

using RD = RenderingDevice;

void TranslucentSurfaceRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("initialize", "device", "vertices", "indices"), &TranslucentSurfaceRD::initialize);
	ClassDB::bind_method(D_METHOD("draw", "framebuffer", "camera", "material", "instance", "maps"), &TranslucentSurfaceRD::draw);
	ClassDB::bind_method(D_METHOD("release"), &TranslucentSurfaceRD::release);
}

RID TranslucentSurfaceRD::keep(RID p_rid) {
	if (p_rid.is_valid()) { owned.push_back(p_rid); }
	return p_rid;
}

void TranslucentSurfaceRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device) {
		if (maps_set.is_valid() && device->uniform_set_is_valid(maps_set)) { device->free_rid(maps_set); }
		if (pipeline.is_valid()) { device->free_rid(pipeline); }
		for (int i = owned.size() - 1; i >= 0; i--) { device->free_rid(owned[i]); }
	}
	owned.clear();
	bound_maps.clear();
	maps_set = RID(); pipeline = RID(); shader = RID();
	device = nullptr; device_id = ObjectID(); framebuffer_format = -1;
}

TranslucentSurfaceRD::~TranslucentSurfaceRD() { release(); }

bool TranslucentSurfaceRD::initialize(RD *p_device, const PackedByteArray &p_vertices, const PackedByteArray &p_indices) {
	release();
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(p_vertices.is_empty() || p_vertices.size() % 44 != 0, false);
	uint32_t count = p_vertices.size() / 44;
	ERR_FAIL_COND_V(p_indices.is_empty() || p_indices.size() % 6 != 0, false);
	for (int i = 0; i < p_indices.size(); i += 2) { ERR_FAIL_COND_V(decode_uint16(p_indices.ptr() + i) >= count, false); }
	device = p_device; device_id = p_device->get_instance_id();
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage;
		stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT;
		String error;
		stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, i == 0 ? translucent_vertex : translucent_fragment, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); }
		stages.push_back(stage);
	}
	shader = keep(device->shader_create_from_spirv(stages, "Translucent surface"));
	ERR_FAIL_COND_V(shader.is_null(), false);
	RID vb = keep(device->vertex_buffer_create(p_vertices.size(), p_vertices));
	Vector<RD::VertexAttribute> attributes;
	Vector<RID> buffers;
	const uint32_t offsets[] = { 0, 12, 24, 32 };
	const RD::DataFormat formats[] = { RD::DATA_FORMAT_R32G32B32_SFLOAT, RD::DATA_FORMAT_R32G32B32_SFLOAT, RD::DATA_FORMAT_R32G32_SFLOAT, RD::DATA_FORMAT_R32G32B32_SFLOAT };
	for (int i = 0; i < 4; i++) {
		RD::VertexAttribute a; a.location = i; a.offset = offsets[i]; a.format = formats[i]; a.stride = 44;
		attributes.push_back(a); buffers.push_back(vb);
	}
	vertex_format = device->vertex_format_create(attributes);
	vertices = keep(device->vertex_array_create(count, vertex_format, buffers));
	RID ib = keep(device->index_buffer_create(p_indices.size() / 2, RD::INDEX_BUFFER_FORMAT_UINT16, p_indices));
	indices = keep(device->index_array_create(ib, 0, p_indices.size() / 2));
	camera_buffer = keep(device->uniform_buffer_create(400));
	material_buffer = keep(device->uniform_buffer_create(400));
	instance_buffer = keep(device->uniform_buffer_create(160));
	Vector<RD::Uniform> uniforms;
	for (int i = 0; i < 3; i++) {
		RD::Uniform u; u.binding = i; u.uniform_type = RD::UNIFORM_TYPE_UNIFORM_BUFFER; u.append_id(i == 0 ? camera_buffer : i == 1 ? material_buffer : instance_buffer); uniforms.push_back(u);
	}
	globals = keep(device->uniform_set_create(uniforms, shader, 0));
	RD::SamplerState s; s.min_filter = RD::SAMPLER_FILTER_LINEAR; s.mag_filter = RD::SAMPLER_FILTER_LINEAR; s.max_lod = 1000; s.use_anisotropy = false; s.anisotropy_max = 1;
	s.repeat_u = RD::SAMPLER_REPEAT_MODE_REPEAT; s.repeat_v = s.repeat_u; s.mip_filter = RD::SAMPLER_FILTER_NEAREST;
	sampler = keep(device->sampler_create(s));
	return vertices.is_valid() && indices.is_valid() && globals.is_valid() && sampler.is_valid();
}

bool TranslucentSurfaceRD::draw(RID p_framebuffer, const PackedByteArray &p_camera, const PackedByteArray &p_material, const PackedByteArray &p_instance, const TypedArray<RID> &p_maps) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || shader.is_null(), false);
	ERR_FAIL_COND_V(p_camera.size() != 400 || p_material.size() != 400 || p_instance.size() != 160, false);
	ERR_FAIL_COND_V(!device->framebuffer_is_valid(p_framebuffer), false);
	{
		ERR_FAIL_COND_V(p_maps.size() != 1, false);
		Vector<RID> next;
		for (int i = 0; i < p_maps.size(); i++) { RID map = p_maps[i]; ERR_FAIL_COND_V(!device->texture_is_valid(map), false); next.push_back(map); }
		if (next != bound_maps || !device->uniform_set_is_valid(maps_set)) {
			if (maps_set.is_valid() && device->uniform_set_is_valid(maps_set)) { device->free_rid(maps_set); }
			Vector<RD::Uniform> maps;
			for (int i = 0; i < p_maps.size(); i++) {
				RD::Uniform u; u.binding = i; u.uniform_type = RD::UNIFORM_TYPE_TEXTURE; u.append_id(next[i]); maps.push_back(u);
			}
			RD::Uniform u; u.binding = 1; u.uniform_type = RD::UNIFORM_TYPE_SAMPLER; u.append_id(sampler); maps.push_back(u);
			maps_set = device->uniform_set_create(maps, shader, 1); bound_maps = next;
			ERR_FAIL_COND_V(maps_set.is_null(), false);
		}
	}
	auto format = device->framebuffer_get_format(p_framebuffer);
	if (format != framebuffer_format || pipeline.is_null()) {
		if (pipeline.is_valid()) { device->free_rid(pipeline); pipeline = RID(); }
		RD::PipelineRasterizationState raster; raster.front_face = RD::POLYGON_FRONT_FACE_COUNTER_CLOCKWISE; raster.cull_mode = RD::POLYGON_CULL_DISABLED;
		RD::PipelineDepthStencilState ds; ds.enable_depth_test = true; ds.enable_depth_write = false; ds.depth_compare_operator = RD::COMPARE_OP_GREATER_OR_EQUAL; ds.enable_stencil = false;
		auto blend = RD::PipelineColorBlendState::create_disabled(2);
		blend.attachments.write[0].enable_blend = true;
		blend.attachments.write[0].src_color_blend_factor = RD::BLEND_FACTOR_SRC_ALPHA; blend.attachments.write[0].dst_color_blend_factor = RD::BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		blend.attachments.write[0].src_alpha_blend_factor = RD::BLEND_FACTOR_ONE; blend.attachments.write[0].dst_alpha_blend_factor = RD::BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		blend.attachments.write[1].enable_blend = true;
		blend.attachments.write[1].src_color_blend_factor = RD::BLEND_FACTOR_SRC_COLOR; blend.attachments.write[1].dst_color_blend_factor = RD::BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
		blend.attachments.write[1].src_alpha_blend_factor = RD::BLEND_FACTOR_ONE; blend.attachments.write[1].dst_alpha_blend_factor = RD::BLEND_FACTOR_ONE;
		pipeline = device->render_pipeline_create(shader, format, vertex_format, RD::RENDER_PRIMITIVE_TRIANGLES, raster, RD::PipelineMultisampleState(), ds, blend);
		ERR_FAIL_COND_V(pipeline.is_null(), false); framebuffer_format = format;
	}
	ERR_FAIL_COND_V(device->buffer_update(camera_buffer, 0, p_camera.size(), p_camera.ptr()) != OK, false);
	ERR_FAIL_COND_V(device->buffer_update(material_buffer, 0, p_material.size(), p_material.ptr()) != OK, false);
	ERR_FAIL_COND_V(device->buffer_update(instance_buffer, 0, p_instance.size(), p_instance.ptr()) != OK, false);
	auto list = device->draw_list_begin(p_framebuffer);
	device->draw_list_bind_render_pipeline(list, pipeline); device->draw_list_bind_vertex_array(list, vertices); device->draw_list_bind_index_array(list, indices);
	device->draw_list_bind_uniform_set(list, globals, 0);
	device->draw_list_bind_uniform_set(list, maps_set, 1);
	device->draw_list_draw(list, true); device->draw_list_end();
	return true;
}
