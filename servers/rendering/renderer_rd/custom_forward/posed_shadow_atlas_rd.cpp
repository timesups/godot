#include "posed_shadow_atlas_rd.h"
#include "posed_shadow_atlas_shaders.h"
#include "core/io/marshalls.h"
#include "core/object/class_db.h"

using RD = RenderingDevice;
void PosedShadowAtlasRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("configure", "device", "size", "bias", "slope"), &PosedShadowAtlasRD::configure);
	ClassDB::bind_method(D_METHOD("add_surface", "vertices", "indices", "mask", "material"), &PosedShadowAtlasRD::add_surface);
	ClassDB::bind_method(D_METHOD("add_shared_surface", "geometry", "mask", "material"), &PosedShadowAtlasRD::add_shared_surface);
	ClassDB::bind_method(D_METHOD("draw_tile", "tile", "light", "poses", "visible"), &PosedShadowAtlasRD::draw_tile);
	ClassDB::bind_method(D_METHOD("get_texture"), &PosedShadowAtlasRD::get_texture);
	ClassDB::bind_method(D_METHOD("release"), &PosedShadowAtlasRD::release);
}
RID PosedShadowAtlasRD::keep(RID p_rid) { if (p_rid.is_valid()) { owned.push_back(p_rid); } return p_rid; }
void PosedShadowAtlasRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device) { for (int i = owned.size() - 1; i >= 0; i--) { device->free_rid(owned[i]); } }
	owned.clear(); surfaces.clear(); texture = RID(); framebuffer = RID(); shader = RID(); pipeline = RID();
	shared_shader = RID(); device = nullptr; device_id = ObjectID();
}
PosedShadowAtlasRD::~PosedShadowAtlasRD() { release(); }

bool PosedShadowAtlasRD::configure(RD *p_device, Vector2i p_size, float p_bias, float p_slope) {
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(p_size.x < 3 || p_size.y < 3 || p_size.x > 16384 || p_size.y > 16384 || !Math::is_finite(p_bias) || !Math::is_finite(p_slope), false);
	release(); device = p_device; device_id = device->get_instance_id(); size = p_size; bias = p_bias; slope = p_slope;
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT; String error;
		stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, i == 0 ? posed_shadow_vertex : posed_shadow_fragment, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); } stages.push_back(stage);
	}
	shader = keep(device->shader_create_from_spirv(stages, "Posed shadow atlas"));
	RD::TextureFormat format; format.width = size.x; format.height = size.y; format.format = RD::DATA_FORMAT_D16_UNORM;
	format.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
	texture = keep(device->texture_create(format, RD::TextureView()));
	Vector<RID> attachments; attachments.push_back(texture); framebuffer = keep(device->framebuffer_create(attachments));
	Vector<RD::VertexAttribute> attrs;
	for (int i = 0; i < 2; i++) { RD::VertexAttribute a; a.location = i; a.offset = i == 0 ? 0 : 12; a.stride = 20; a.format = i == 0 ? RD::DATA_FORMAT_R32G32B32_SFLOAT : RD::DATA_FORMAT_R32G32_SFLOAT; attrs.push_back(a); }
	vertex_format = device->vertex_format_create(attrs);
	RD::PipelineRasterizationState raster; raster.cull_mode = RD::POLYGON_CULL_DISABLED; raster.depth_bias_enabled = true; raster.depth_bias_constant_factor = p_bias; raster.depth_bias_slope_factor = p_slope;
	RD::PipelineDepthStencilState ds; ds.enable_depth_test = true; ds.enable_depth_write = true; ds.depth_compare_operator = RD::COMPARE_OP_GREATER_OR_EQUAL;
	pipeline = keep(device->render_pipeline_create(shader, device->framebuffer_get_format(framebuffer), vertex_format, RD::RENDER_PRIMITIVE_TRIANGLES, raster, RD::PipelineMultisampleState(), ds, RD::PipelineColorBlendState()));
	RD::SamplerState s; s.min_filter = RD::SAMPLER_FILTER_LINEAR; s.mag_filter = RD::SAMPLER_FILTER_LINEAR; s.use_anisotropy = true; s.anisotropy_max = 8; s.max_lod = 1000;
	s.repeat_u = RD::SAMPLER_REPEAT_MODE_REPEAT; s.repeat_v = RD::SAMPLER_REPEAT_MODE_REPEAT; sampler = keep(device->sampler_create(s));
	light_buffer = keep(device->storage_buffer_create(80));
	if (pipeline.is_null() || sampler.is_null() || light_buffer.is_null()) { release(); return false; }
	device->draw_list_begin(framebuffer, RD::DRAW_CLEAR_DEPTH, Vector<Color>(), 0.0f); device->draw_list_end();
	return true;
}

int PosedShadowAtlasRD::add_surface(const PackedByteArray &p_vertices, const PackedByteArray &p_indices, RID p_mask, const PackedByteArray &p_material) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || pipeline.is_null(), -1);
	ERR_FAIL_COND_V(p_vertices.is_empty() || p_vertices.size() % 20 != 0 || p_indices.is_empty() || p_indices.size() % 6 != 0 || p_material.size() != 16, -1);
	ERR_FAIL_COND_V(!device->texture_is_valid(p_mask) || decode_uint32(p_material.ptr()) > 2, -1);
	uint32_t count = p_vertices.size() / 20;
	for (int i = 0; i < p_indices.size(); i += 2) { ERR_FAIL_COND_V(decode_uint16(p_indices.ptr() + i) >= count, -1); }
	Surface surface; surface.material = p_material; surface.pipeline = pipeline;
	RID vb = keep(device->vertex_buffer_create(p_vertices.size(), p_vertices)); Vector<RID> buffers; buffers.push_back(vb); buffers.push_back(vb);
	surface.vertices = keep(device->vertex_array_create(count, vertex_format, buffers));
	RID ib = keep(device->index_buffer_create(p_indices.size() / 2, RD::INDEX_BUFFER_FORMAT_UINT16, p_indices)); surface.indices = keep(device->index_array_create(ib, 0, p_indices.size() / 2));
	surface.pose = keep(device->storage_buffer_create(64));
	Vector<RD::Uniform> uniforms;
	RD::Uniform map; map.binding = 1; map.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; map.append_id(sampler); map.append_id(p_mask); uniforms.push_back(map);
	for (int i = 2; i < 4; i++) { RD::Uniform u; u.binding = i; u.uniform_type = RD::UNIFORM_TYPE_STORAGE_BUFFER; u.append_id(i == 2 ? light_buffer : surface.pose); uniforms.push_back(u); }
	surface.bindings = keep(device->uniform_set_create(uniforms, shader, 0));
	ERR_FAIL_COND_V(surface.vertices.is_null() || surface.indices.is_null() || surface.bindings.is_null(), -1);
	surfaces.push_back(surface); return surfaces.size() - 1;
}

int PosedShadowAtlasRD::add_shared_surface(const Ref<SharedGeometryRD> &p_geometry, RID p_mask, const PackedByteArray &p_material) {
 ERR_FAIL_COND_V(!device || device != RD::get_singleton() || ObjectDB::get_instance(device_id) != device || pipeline.is_null(), -1);
 ERR_FAIL_COND_V(p_geometry.is_null() || p_material.size() != 16 || !device->texture_is_valid(p_mask) || decode_uint32(p_material.ptr()) > 2, -1);
 Surface surface; RD::VertexFormatID format;
 ERR_FAIL_COND_V(!p_geometry->get_draw_views(17, surface.vertices, surface.indices, format), -1);
 if (shared_shader.is_null()) {
  Vector<RD::ShaderStageSPIRVData> stages;
  String vertex = String(posed_shadow_vertex).replace("layout(location=1) in vec2 surface_uv;", "layout(location=4) in vec2 surface_uv;");
  vertex = vertex.replace("in vec3 world_position;", "in vec3 local_position;");
  vertex = vertex.replace("vec3 p=world_position", "vec3 world_position=local_position+origin.xyz;\n    vec3 p=world_position");
  for (int i = 0; i < 2; i++) {
   RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT; String error;
   stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, i == 0 ? vertex : String(posed_shadow_fragment), RD::SHADER_LANGUAGE_GLSL, &error);
   ERR_FAIL_COND_V_MSG(!error.is_empty() || stage.spirv.is_empty(), -1, error); stages.push_back(stage);
  }
  shared_shader = keep(device->shader_create_from_spirv(stages, "Shared posed shadow atlas"));
 }
 RD::PipelineRasterizationState raster; raster.cull_mode = RD::POLYGON_CULL_DISABLED; raster.depth_bias_enabled = true; raster.depth_bias_constant_factor = bias; raster.depth_bias_slope_factor = slope;
 RD::PipelineDepthStencilState ds; ds.enable_depth_test = true; ds.enable_depth_write = true; ds.depth_compare_operator = RD::COMPARE_OP_GREATER_OR_EQUAL;
 surface.pipeline = keep(device->render_pipeline_create(shared_shader, device->framebuffer_get_format(framebuffer), format, RD::RENDER_PRIMITIVE_TRIANGLES, raster, RD::PipelineMultisampleState(), ds, RD::PipelineColorBlendState()));
 surface.geometry = p_geometry->retain_current(); surface.material = p_material;
 surface.pose = keep(device->storage_buffer_create(64));
 Vector<RD::Uniform> uniforms;
 RD::Uniform map; map.binding = 1; map.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; map.append_id(sampler); map.append_id(p_mask); uniforms.push_back(map);
 for (int i = 2; i < 4; i++) { RD::Uniform u; u.binding = i; u.uniform_type = RD::UNIFORM_TYPE_STORAGE_BUFFER; u.append_id(i == 2 ? light_buffer : surface.pose); uniforms.push_back(u); }
 surface.bindings = keep(device->uniform_set_create(uniforms, shared_shader, 0));
 ERR_FAIL_COND_V(surface.pipeline.is_null() || surface.bindings.is_null(), -1);
 surfaces.push_back(surface); return surfaces.size() - 1;
}

bool PosedShadowAtlasRD::draw_tile(Rect2i p_tile, const PackedByteArray &p_light, const TypedArray<PackedByteArray> &p_poses, const PackedByteArray &p_visible) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || pipeline.is_null(), false);
	ERR_FAIL_COND_V(p_tile.position.x < 0 || p_tile.position.y < 0 || p_tile.size.x < 3 || p_tile.size.y < 3 || p_tile.size.x > size.x - p_tile.position.x || p_tile.size.y > size.y - p_tile.position.y, false);
	ERR_FAIL_COND_V(p_light.size() != 80 || p_poses.size() != surfaces.size() || p_visible.size() != surfaces.size(), false);
	for (int i = 0; i < surfaces.size(); i++) { ERR_FAIL_COND_V(surfaces[i].geometry.is_valid() && !surfaces[i].geometry->is_current(), false); PackedByteArray pose = p_poses[i]; ERR_FAIL_COND_V(pose.size() != 64 || !device->uniform_set_is_valid(surfaces[i].bindings), false); }
	ERR_FAIL_COND_V(device->buffer_update(light_buffer, 0, 80, p_light.ptr()) != OK, false);
	for (int i = 0; i < surfaces.size(); i++) { PackedByteArray pose = p_poses[i]; ERR_FAIL_COND_V(device->buffer_update(surfaces[i].pose, 0, 64, pose.ptr()) != OK, false); }
	auto list = device->draw_list_begin(framebuffer, RD::DRAW_CLEAR_DEPTH, Vector<Color>(), 0.0f, 0, p_tile);
	device->draw_list_enable_scissor(list, Rect2i(p_tile.position + Vector2i(1, 1), p_tile.size - Vector2i(2, 2)));
	device->draw_list_bind_render_pipeline(list, pipeline);
	for (int i = 0; i < surfaces.size(); i++) {
		if (!p_visible[i]) { continue; } const auto &s = surfaces[i];
		device->draw_list_bind_render_pipeline(list, s.pipeline);
		device->draw_list_bind_vertex_array(list, s.vertices); device->draw_list_bind_index_array(list, s.indices); device->draw_list_bind_uniform_set(list, s.bindings, 0);
		device->draw_list_set_push_constant(list, s.material.ptr(), 16); device->draw_list_draw(list, true);
	}
	device->draw_list_end(); return true;
}
