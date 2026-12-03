#include "local_visibility_rd.h"
#include "local_visibility_shaders.h"
#include "core/object/class_db.h"
#include "core/io/marshalls.h"

using RD = RenderingDevice;
void LocalVisibilityRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("configure", "device", "atlas", "raster", "reference_clip"), &LocalVisibilityRD::configure);
	ClassDB::bind_method(D_METHOD("add_surface", "vertices", "indices", "mask", "two_sided"), &LocalVisibilityRD::add_surface);
	ClassDB::bind_method(D_METHOD("add_shared_surface", "geometry", "mask", "two_sided"), &LocalVisibilityRD::add_shared_surface);
	ClassDB::bind_method(D_METHOD("draw", "framebuffer", "scene", "models", "visible"), &LocalVisibilityRD::draw);
	ClassDB::bind_method(D_METHOD("release"), &LocalVisibilityRD::release);
}
RID LocalVisibilityRD::keep(RID p_rid) { if (p_rid.is_valid()) { owned.push_back(p_rid); } return p_rid; }
void LocalVisibilityRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device) { for (int i = owned.size() - 1; i >= 0; i--) { device->free_rid(owned[i]); } }
	owned.clear(); surfaces.clear(); pipelines.clear(); shader = RID(); shared_shader = RID(); atlas = RID(); device = nullptr; device_id = ObjectID();
}
LocalVisibilityRD::~LocalVisibilityRD() { release(); }
bool LocalVisibilityRD::configure(RD *p_device, RID p_atlas, const PackedByteArray &p_raster, bool p_reference_clip) {
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(p_raster.size() != 128 || !p_device->texture_is_valid(p_atlas), false);
	auto format = p_device->texture_get_format(p_atlas);
	ERR_FAIL_COND_V(format.format != RD::DATA_FORMAT_D16_UNORM || format.texture_type != RD::TEXTURE_TYPE_2D || !(format.usage_bits & RD::TEXTURE_USAGE_SAMPLING_BIT), false);
	release(); device = p_device; device_id = device->get_instance_id(); atlas = p_atlas;
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT;
		String code = i == 0 ? local_visibility_vertex : local_visibility_fragment;
		if (i == 0 && p_reference_clip) { code = code.replace("#version 450", "#version 450\n#define NATIVE_RECEIVER_CLIP"); }
		String error; stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, code, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); } stages.push_back(stage);
	}
	shader = keep(device->shader_create_from_spirv(stages, "Local visibility"));
	{
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT;
		String code = i == 0 ? local_visibility_vertex : local_visibility_fragment;
		if (i == 0 && p_reference_clip) { code = code.replace("#version 450", "#version 450\n#define NATIVE_RECEIVER_CLIP"); }
		if (i == 0) { code = code.replace("#version 450", "#version 450\n#define SHARED_CHARACTER_GEOMETRY"); }
		String error; stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, code, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); } stages.push_back(stage);
	}
	shared_shader = keep(device->shader_create_from_spirv(stages, "Local visibility"));
	}

	scene = keep(device->storage_buffer_create(304)); raster = keep(device->storage_buffer_create(128, p_raster));
	RD::SamplerState s; s.min_filter = RD::SAMPLER_FILTER_LINEAR; s.mag_filter = RD::SAMPLER_FILTER_LINEAR; s.use_anisotropy = true; s.anisotropy_max = 8; s.max_lod = 1000; s.repeat_u = RD::SAMPLER_REPEAT_MODE_REPEAT; s.repeat_v = RD::SAMPLER_REPEAT_MODE_REPEAT;
	sampler = keep(device->sampler_create(s));
	s = RD::SamplerState(); s.min_filter = RD::SAMPLER_FILTER_LINEAR; s.mag_filter = RD::SAMPLER_FILTER_LINEAR; s.enable_compare = true; s.compare_op = RD::COMPARE_OP_GREATER; shadow_sampler = keep(device->sampler_create(s));
	Vector<RD::VertexAttribute> attrs;
	const int offsets[] = { 0, 16, 28, 40 };
	const RD::DataFormat formats[] = { RD::DATA_FORMAT_R32G32B32A32_SFLOAT, RD::DATA_FORMAT_R32G32B32_SFLOAT, RD::DATA_FORMAT_R32G32B32_SFLOAT, RD::DATA_FORMAT_R32G32_SFLOAT };
	for (int i = 0; i < 4; i++) { RD::VertexAttribute a; a.location = i; a.offset = offsets[i]; a.stride = 48; a.format = formats[i]; attrs.push_back(a); }
	vertex_format = device->vertex_format_create(attrs);
	if (shader.is_null() || scene.is_null() || raster.is_null() || sampler.is_null() || shadow_sampler.is_null()) { release(); return false; }
	return true;
}
int LocalVisibilityRD::add_surface(const PackedByteArray &p_vertices, const PackedByteArray &p_indices, RID p_mask, bool p_two_sided) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || shader.is_null(), -1);
	ERR_FAIL_COND_V(p_vertices.is_empty() || p_vertices.size() % 48 || p_indices.is_empty() || p_indices.size() % 6 || !device->texture_is_valid(p_mask), -1);
	uint32_t count = p_vertices.size() / 48;
	for (int i = 0; i < p_indices.size(); i += 2) { ERR_FAIL_COND_V(decode_uint16(p_indices.ptr() + i) >= count, -1); }
	Surface s; s.shader = shader; s.format = vertex_format; s.two_sided = p_two_sided;
	RID vb = keep(device->vertex_buffer_create(p_vertices.size(), p_vertices)); Vector<RID> buffers; for (int i = 0; i < 4; i++) { buffers.push_back(vb); }
	s.vertices = keep(device->vertex_array_create(count, vertex_format, buffers));
	RID ib = keep(device->index_buffer_create(p_indices.size() / 2, RD::INDEX_BUFFER_FORMAT_UINT16, p_indices)); s.indices = keep(device->index_array_create(ib, 0, p_indices.size() / 2));
	s.model = keep(device->storage_buffer_create(64));
	Vector<RD::Uniform> uniforms;
	for (int i = 1; i <= 5; i++) {
		RD::Uniform u; u.binding = i;
		if (i == 3 || i == 4) { u.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; u.append_id(i == 3 ? sampler : shadow_sampler); u.append_id(i == 3 ? p_mask : atlas); }
		else { u.uniform_type = RD::UNIFORM_TYPE_STORAGE_BUFFER; u.append_id(i == 1 ? s.model : i == 2 ? scene : raster); }
		uniforms.push_back(u);
	}
	s.bindings = keep(device->uniform_set_create(uniforms, shader, 0));
	ERR_FAIL_COND_V(s.vertices.is_null() || s.indices.is_null() || s.bindings.is_null(), -1);
	// Appending after a draw invalidates the per-surface pipeline table.
 for (const KeyValue<int64_t, Vector<RID>> &entry : pipelines) {
  for (RID cached : entry.value) { device->free_rid(cached); owned.erase(cached); }
 }
 pipelines.clear();
 surfaces.push_back(s); return surfaces.size() - 1;
}int LocalVisibilityRD::add_shared_surface(const Ref<SharedGeometryRD> &p_geometry, RID p_mask, bool p_two_sided) {
	ERR_FAIL_COND_V(!device || device != RD::get_singleton() || p_geometry.is_null() || ObjectDB::get_instance(device_id) != device || shader.is_null(), -1);
	ERR_FAIL_COND_V(!device->texture_is_valid(p_mask), -1);
	Surface s; s.shader = shared_shader; s.geometry = p_geometry->retain_current(); s.two_sided = p_two_sided;
	ERR_FAIL_COND_V(!p_geometry->get_draw_views(401, s.vertices, s.indices, s.format), -1);
	s.model = keep(device->storage_buffer_create(64));
	Vector<RD::Uniform> uniforms;
	for (int i = 1; i <= 5; i++) {
		RD::Uniform u; u.binding = i;
		if (i == 3 || i == 4) { u.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; u.append_id(i == 3 ? sampler : shadow_sampler); u.append_id(i == 3 ? p_mask : atlas); }
		else { u.uniform_type = RD::UNIFORM_TYPE_STORAGE_BUFFER; u.append_id(i == 1 ? s.model : i == 2 ? scene : raster); }
		uniforms.push_back(u);
	}
	s.bindings = keep(device->uniform_set_create(uniforms, shared_shader, 0));
	ERR_FAIL_COND_V(s.vertices.is_null() || s.indices.is_null() || s.bindings.is_null(), -1);
	// Appending after a draw invalidates the per-surface pipeline table.
 for (const KeyValue<int64_t, Vector<RID>> &entry : pipelines) {
  for (RID cached : entry.value) { device->free_rid(cached); owned.erase(cached); }
 }
 pipelines.clear();
 surfaces.push_back(s); return surfaces.size() - 1;
}
bool LocalVisibilityRD::draw(RID p_framebuffer, const PackedByteArray &p_scene, const TypedArray<PackedByteArray> &p_models, const PackedByteArray &p_visible) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || shader.is_null(), false);
	ERR_FAIL_COND_V(!device->framebuffer_is_valid(p_framebuffer) || p_scene.size() != 304 || p_models.size() != surfaces.size() || p_visible.size() != surfaces.size(), false);
	for (int i = 0; i < surfaces.size(); i++) { ERR_FAIL_COND_V(surfaces[i].geometry.is_valid() && !surfaces[i].geometry->is_current(), false); PackedByteArray model = p_models[i]; ERR_FAIL_COND_V(model.size() != 64 || !device->uniform_set_is_valid(surfaces[i].bindings), false); }
	int64_t format = device->framebuffer_get_format(p_framebuffer);
	if (!pipelines.has(format)) {
		Vector<RID> pair;
		for (int i = 0; i < surfaces.size(); i++) {
			RD::PipelineRasterizationState rs; rs.front_face = surfaces[i].geometry.is_valid() ? RD::POLYGON_FRONT_FACE_CLOCKWISE : RD::POLYGON_FRONT_FACE_COUNTER_CLOCKWISE; rs.cull_mode = surfaces[i].two_sided ? RD::POLYGON_CULL_DISABLED : RD::POLYGON_CULL_BACK;
			RD::PipelineDepthStencilState ds; ds.enable_depth_test = true; ds.enable_depth_write = true; ds.depth_compare_operator = RD::COMPARE_OP_GREATER_OR_EQUAL;
			RD::PipelineColorBlendState bs; bs.attachments.push_back(RD::PipelineColorBlendState::Attachment());
			RID pipeline = keep(device->render_pipeline_create(surfaces[i].shader, format, surfaces[i].format, RD::RENDER_PRIMITIVE_TRIANGLES, rs, RD::PipelineMultisampleState(), ds, bs));
			ERR_FAIL_COND_V(pipeline.is_null(), false); pair.push_back(pipeline);
		}
		pipelines.insert(format, pair);
	}
	ERR_FAIL_COND_V(device->buffer_update(scene, 0, 304, p_scene.ptr()) != OK, false);
	for (int i = 0; i < surfaces.size(); i++) { PackedByteArray model = p_models[i]; ERR_FAIL_COND_V(device->buffer_update(surfaces[i].model, 0, 64, model.ptr()) != OK, false); }
	Vector<Color> clear; clear.push_back(Color(1, 1, 0, 0));
	auto list = device->draw_list_begin(p_framebuffer, RD::DRAW_CLEAR_COLOR_0 | RD::DRAW_CLEAR_DEPTH, clear, 0.0f);
	for (int i = 0; i < surfaces.size(); i++) {
		if (!p_visible[i]) { continue; } const auto &s = surfaces[i];
		device->draw_list_bind_render_pipeline(list, pipelines[format][i]);
		device->draw_list_bind_vertex_array(list, s.vertices); device->draw_list_bind_index_array(list, s.indices); device->draw_list_bind_uniform_set(list, s.bindings, 0); device->draw_list_draw(list, true);
	}
	device->draw_list_end(); return true;
}
