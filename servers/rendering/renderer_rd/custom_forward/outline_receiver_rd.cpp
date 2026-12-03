#include "outline_receiver_rd.h"
#include "outline_receiver_shaders.h"
#include "core/object/class_db.h"
#include "core/io/marshalls.h"
using RD = RenderingDevice;
void OutlineReceiverRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("configure", "device", "camera"), &OutlineReceiverRD::configure);
	ClassDB::bind_method(D_METHOD("add_surface", "vertices", "indices", "width", "mask", "hair"), &OutlineReceiverRD::add_surface);
	ClassDB::bind_method(D_METHOD("add_shared_surface", "geometry", "width", "mask", "depth_offset", "hair"), &OutlineReceiverRD::add_shared_surface, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("draw", "framebuffer", "size", "changes", "visible"), &OutlineReceiverRD::draw);
	ClassDB::bind_method(D_METHOD("release"), &OutlineReceiverRD::release);
}
RID OutlineReceiverRD::keep(RID p_rid) { if (p_rid.is_valid()) { owned.push_back(p_rid); } return p_rid; }
void OutlineReceiverRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device) { for (int i = owned.size() - 1; i >= 0; i--) { device->free_rid(owned[i]); } }
	owned.clear(); surfaces.clear(); pipelines.clear(); shader = RID(); shared_shader = RID(); camera = RID(); sampler = RID(); device = nullptr; device_id = ObjectID();
}
OutlineReceiverRD::~OutlineReceiverRD() { release(); }
bool OutlineReceiverRD::configure(RD *p_device, const PackedByteArray &p_camera) {
	ERR_FAIL_NULL_V(p_device, false); ERR_FAIL_COND_V(p_camera.size() != 64, false);
	release(); device = p_device; device_id = device->get_instance_id();
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT; String error;
		stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, i == 0 ? outline_receiver_vertex : outline_receiver_fragment, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); } stages.push_back(stage);
	}
	shader = keep(device->shader_create_from_spirv(stages, "Posed outline receivers")); camera = keep(device->storage_buffer_create(64, p_camera));
	{
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT; String error;
		stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, i == 0 ? String(outline_receiver_vertex).replace("#version 450", "#version 450\n#define SHARED_CHARACTER_GEOMETRY") : String(outline_receiver_fragment), RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); } stages.push_back(stage);
	}
	shared_shader = keep(device->shader_create_from_spirv(stages, "Posed outline receivers"));
	}

	RD::SamplerState s; s.min_filter = RD::SAMPLER_FILTER_LINEAR; s.mag_filter = RD::SAMPLER_FILTER_LINEAR; s.use_anisotropy = true; s.anisotropy_max = 8; s.max_lod = 1000; s.repeat_u = RD::SAMPLER_REPEAT_MODE_REPEAT; s.repeat_v = RD::SAMPLER_REPEAT_MODE_REPEAT;
	sampler = keep(device->sampler_create(s));
	Vector<RD::VertexAttribute> attrs;
	for (int i = 0; i < 3; i++) { RD::VertexAttribute a; a.location = i; a.offset = i * 16; a.stride = 48; a.format = RD::DATA_FORMAT_R32G32B32A32_SFLOAT; attrs.push_back(a); }
	vertex_format = device->vertex_format_create(attrs);
	if (shader.is_null() || camera.is_null() || sampler.is_null()) { release(); return false; } return true;
}
int OutlineReceiverRD::add_surface(const PackedByteArray &p_vertices, const PackedByteArray &p_indices, RID p_width, RID p_mask, bool p_hair) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || shader.is_null(), -1);
	ERR_FAIL_COND_V(p_vertices.is_empty() || p_vertices.size() % 48 || p_indices.is_empty() || p_indices.size() % 6 || !device->texture_is_valid(p_width) || !device->texture_is_valid(p_mask), -1);
	uint32_t count = p_vertices.size() / 48;
	for (int i = 0; i < p_indices.size(); i += 2) { ERR_FAIL_COND_V(decode_uint16(p_indices.ptr() + i) >= count, -1); }
	Surface s; s.shader = shader; s.format = vertex_format; s.hair = p_hair;
	RID vb = keep(device->vertex_buffer_create(p_vertices.size(), p_vertices)); Vector<RID> buffers; for (int i = 0; i < 3; i++) { buffers.push_back(vb); }
	s.vertices = keep(device->vertex_array_create(count, vertex_format, buffers));
	RID ib = keep(device->index_buffer_create(p_indices.size() / 2, RD::INDEX_BUFFER_FORMAT_UINT16, p_indices)); s.indices = keep(device->index_array_create(ib, 0, p_indices.size() / 2));
	Vector<RD::Uniform> uniforms;
	RD::Uniform u; u.binding = 1; u.uniform_type = RD::UNIFORM_TYPE_STORAGE_BUFFER; u.append_id(camera); uniforms.push_back(u);
	for (int i = 2; i < 4; i++) { RD::Uniform map; map.binding = i; map.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; map.append_id(sampler); map.append_id(i == 2 ? p_width : p_mask); uniforms.push_back(map); }
	s.bindings = keep(device->uniform_set_create(uniforms, shader, 0));
	ERR_FAIL_COND_V(s.vertices.is_null() || s.indices.is_null() || s.bindings.is_null(), -1);
	// Appending after a draw invalidates the per-surface pipeline table.
 for (const KeyValue<int64_t, Vector<RID>> &entry : pipelines) {
  for (RID cached : entry.value) { device->free_rid(cached); owned.erase(cached); }
 }
 pipelines.clear();
 surfaces.push_back(s); return surfaces.size() - 1;
}int OutlineReceiverRD::add_shared_surface(const Ref<SharedGeometryRD> &p_geometry, RID p_width, RID p_mask, float p_depth_offset, bool p_hair) {
	ERR_FAIL_COND_V(!device || device != RD::get_singleton() || p_geometry.is_null() || ObjectDB::get_instance(device_id) != device || shader.is_null(), -1);
	ERR_FAIL_COND_V(!device->texture_is_valid(p_width) || !device->texture_is_valid(p_mask), -1);
	Surface s; s.shader = shared_shader; s.geometry = p_geometry->retain_current(); s.hair = p_hair; s.depth_offset = p_depth_offset;
	ERR_FAIL_COND_V(!Math::is_finite(p_depth_offset), -1);
	ERR_FAIL_COND_V(!p_geometry->get_draw_views(208, s.vertices, s.indices, s.format), -1);
	Vector<RD::Uniform> uniforms;
	RD::Uniform u; u.binding = 1; u.uniform_type = RD::UNIFORM_TYPE_STORAGE_BUFFER; u.append_id(camera); uniforms.push_back(u);
	for (int i = 2; i < 4; i++) { RD::Uniform map; map.binding = i; map.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; map.append_id(sampler); map.append_id(i == 2 ? p_width : p_mask); uniforms.push_back(map); }
	s.bindings = keep(device->uniform_set_create(uniforms, shared_shader, 0));
	ERR_FAIL_COND_V(s.vertices.is_null() || s.indices.is_null() || s.bindings.is_null(), -1);
	// Appending after a draw invalidates the per-surface pipeline table.
 for (const KeyValue<int64_t, Vector<RID>> &entry : pipelines) {
  for (RID cached : entry.value) { device->free_rid(cached); owned.erase(cached); }
 }
 pipelines.clear();
 surfaces.push_back(s); return surfaces.size() - 1;
}
bool OutlineReceiverRD::draw(RID p_framebuffer, Vector2i p_size, const TypedArray<PackedByteArray> &p_changes, const PackedByteArray &p_visible) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || shader.is_null(), false);
	ERR_FAIL_COND_V(!device->framebuffer_is_valid(p_framebuffer) || p_size.x < 1 || p_size.y < 1 || device->framebuffer_get_size(p_framebuffer) != Size2(p_size) || p_changes.size() != surfaces.size() || p_visible.size() != surfaces.size(), false);
	for (int i = 0; i < surfaces.size(); i++) { ERR_FAIL_COND_V(surfaces[i].geometry.is_valid() && !surfaces[i].geometry->is_current(), false); PackedByteArray change = p_changes[i]; ERR_FAIL_COND_V(change.size() != 64 || !device->uniform_set_is_valid(surfaces[i].bindings), false); }
	int64_t format = device->framebuffer_get_format(p_framebuffer);
	if (!pipelines.has(format)) {
		Vector<RID> pair;
		for (int i = 0; i < surfaces.size(); i++) {
			RD::PipelineRasterizationState rs; rs.front_face = surfaces[i].geometry.is_valid() ? RD::POLYGON_FRONT_FACE_CLOCKWISE : RD::POLYGON_FRONT_FACE_COUNTER_CLOCKWISE; rs.cull_mode = RD::POLYGON_CULL_FRONT;
			RD::PipelineDepthStencilState ds; ds.enable_depth_test = true; ds.enable_depth_write = true; ds.depth_compare_operator = RD::COMPARE_OP_GREATER_OR_EQUAL; ds.enable_stencil = true;
			ds.front_op.fail = RD::STENCIL_OP_KEEP; ds.front_op.depth_fail = RD::STENCIL_OP_KEEP; ds.front_op.pass = RD::STENCIL_OP_REPLACE;
			ds.front_op.compare = surfaces[i].hair ? RD::COMPARE_OP_GREATER_OR_EQUAL : RD::COMPARE_OP_ALWAYS; ds.front_op.reference = 36; ds.front_op.compare_mask = surfaces[i].hair ? 16 : 255; ds.front_op.write_mask = surfaces[i].hair ? 239 : 255; ds.back_op = ds.front_op;
			RD::PipelineColorBlendState bs; RD::PipelineColorBlendState::Attachment color; color.write_r = false; color.write_g = false; color.write_b = false; color.write_a = false; bs.attachments.push_back(color);
			RID pipeline = keep(device->render_pipeline_create(surfaces[i].shader, format, surfaces[i].format, RD::RENDER_PRIMITIVE_TRIANGLES, rs, RD::PipelineMultisampleState(), ds, bs)); ERR_FAIL_COND_V(pipeline.is_null(), false); pair.push_back(pipeline);
		} pipelines.insert(format, pair);
	}
	auto list = device->draw_list_begin(p_framebuffer);
	for (int i = 0; i < surfaces.size(); i++) {
		if (!p_visible[i]) { continue; } const auto &s = surfaces[i]; PackedByteArray push = p_changes[i]; push.resize(80); encode_float(p_size.x, push.ptrw() + 64); encode_float(p_size.y, push.ptrw() + 68); encode_float(s.hair ? 1.0f : 0.0f, push.ptrw() + 72); encode_float(s.depth_offset, push.ptrw() + 76);
		device->draw_list_bind_render_pipeline(list, pipelines[format][i]); device->draw_list_bind_vertex_array(list, s.vertices); device->draw_list_bind_index_array(list, s.indices); device->draw_list_bind_uniform_set(list, s.bindings, 0); device->draw_list_set_push_constant(list, push.ptr(), 80); device->draw_list_draw(list, true);
	}
	device->draw_list_end(); return true;
}
