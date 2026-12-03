#include "shared_geometry_rd.h"
#include "core/object/class_db.h"
#include "servers/rendering/renderer_rd/storage_rd/mesh_storage.h"
#include "servers/rendering/rendering_server.h"

using RD = RenderingDevice;
SafeNumeric<uint64_t> SharedGeometryRD::active_leases;

void SharedGeometryRD::_bind_methods() {
	ClassDB::bind_static_method("SharedGeometryRD", D_METHOD("get_global_statistics"), &SharedGeometryRD::get_global_statistics);
	ClassDB::bind_method(D_METHOD("acquire", "mesh", "surface"), &SharedGeometryRD::acquire);
	ClassDB::bind_method(D_METHOD("is_current"), &SharedGeometryRD::is_current);
	ClassDB::bind_method(D_METHOD("get_statistics"), &SharedGeometryRD::get_statistics);
	ClassDB::bind_method(D_METHOD("create_pipeline", "shader", "framebuffer", "input_mask"), &SharedGeometryRD::create_pipeline);
	ClassDB::bind_method(D_METHOD("draw", "draw_list", "pipeline", "input_mask"), &SharedGeometryRD::draw);
	ClassDB::bind_method(D_METHOD("release"), &SharedGeometryRD::release);
}

bool SharedGeometryRD::acquire(const Ref<Resource> &p_mesh, int p_surface) {
	ERR_FAIL_COND_V(!RenderingServer::get_singleton()->is_on_render_thread(), false);
	auto *storage = RendererRD::MeshStorage::get_singleton();
	if (!storage || p_mesh.is_null() || p_surface < 0) {
		return false;
	}
	RID candidate = p_mesh->get_rid();
	Dictionary info = storage->mesh_get_shared_geometry_info(candidate);
	if (info.is_empty() || p_surface >= int(info["surface_count"])) {
		return false;
	}
	void *s = storage->mesh_get_surface(candidate, uint32_t(p_surface));
	uint64_t format = storage->mesh_surface_get_format(s);
	if (storage->mesh_surface_get_primitive(s) != RSE::PRIMITIVE_TRIANGLES ||
			storage->mesh_get_blend_shape_count(candidate) != 0 ||
			(format & (RSE::ARRAY_FORMAT_BONES | RSE::ARRAY_FORMAT_WEIGHTS | RSE::ARRAY_FLAG_COMPRESS_ATTRIBUTES | RSE::ARRAY_FLAG_USE_2D_VERTICES))) {
		return false;
	}
	if (source.is_null()) {
		active_leases.increment();
	}
	source = p_mesh;
	mesh = candidate;
	surface = p_surface;
	revision = info["revision"];
	return true;
}

void *SharedGeometryRD::resolve() const {
	if (!RenderingServer::get_singleton()->is_on_render_thread() || source.is_null()) {
		return nullptr;
	}
	auto *storage = RendererRD::MeshStorage::get_singleton();
	if (!storage) {
		return nullptr;
	}
	Dictionary info = storage->mesh_get_shared_geometry_info(mesh);
	if (info.is_empty() || uint64_t(info["revision"]) != revision || surface >= int(info["surface_count"])) {
		return nullptr;
	}
	return storage->mesh_get_surface(mesh, uint32_t(surface));
}

bool SharedGeometryRD::is_current() const {
	return resolve() != nullptr;
}

Dictionary SharedGeometryRD::get_global_statistics() {
	ERR_FAIL_COND_V(!RenderingServer::get_singleton()->is_on_render_thread(), Dictionary());
	auto *storage = RendererRD::MeshStorage::get_singleton();
	Dictionary result = storage ? storage->get_shared_geometry_statistics() : Dictionary();
	result["active_leases"] = active_leases.get();
	return result;
}

Dictionary SharedGeometryRD::get_statistics() const {
	ERR_FAIL_COND_V(!RenderingServer::get_singleton()->is_on_render_thread(), Dictionary());
	auto *storage = RendererRD::MeshStorage::get_singleton();
	return storage && source.is_valid() ? storage->mesh_get_shared_geometry_info(mesh) : Dictionary();
}

RID SharedGeometryRD::create_pipeline(RID p_shader, RID p_framebuffer, int64_t p_input_mask) {
	void *s = resolve();
	if (!s || p_input_mask <= 0 || uint64_t(p_input_mask) >= (1ULL << RSE::ARRAY_INDEX)) {
		return RID();
	}
	auto *storage = RendererRD::MeshStorage::get_singleton();
	uint64_t format = storage->mesh_surface_get_format(s);
	if ((uint64_t(p_input_mask) & format) != uint64_t(p_input_mask)) {
		return RID();
	}
	RID vertices;
	RD::VertexFormatID vertex_format;
	storage->mesh_surface_get_vertex_arrays_and_format(s, p_input_mask, false, false, vertices, vertex_format);
	RD::PipelineRasterizationState raster;
	raster.cull_mode = RD::POLYGON_CULL_DISABLED;
	RD::PipelineColorBlendState blend;
	blend.attachments.push_back(RD::PipelineColorBlendState::Attachment());
	RID pipeline = RD::get_singleton()->render_pipeline_create(p_shader, RD::get_singleton()->framebuffer_get_format(p_framebuffer), vertex_format,
			RD::RENDER_PRIMITIVE_TRIANGLES, raster, RD::PipelineMultisampleState(), RD::PipelineDepthStencilState(), blend);
	if (pipeline.is_valid()) {
		pipeline_formats.insert(pipeline, vertex_format);
	}
	return pipeline;
}

bool SharedGeometryRD::draw(int64_t p_draw_list, RID p_pipeline, int64_t p_input_mask) {
	void *s = resolve();
	if (!s || p_input_mask <= 0 || uint64_t(p_input_mask) >= (1ULL << RSE::ARRAY_INDEX) || !RD::get_singleton()->render_pipeline_is_valid(p_pipeline)) {
		return false;
	}
	auto *storage = RendererRD::MeshStorage::get_singleton();
	if ((uint64_t(p_input_mask) & storage->mesh_surface_get_format(s)) != uint64_t(p_input_mask)) {
		return false;
	}
	RID vertices;
	RD::VertexFormatID vertex_format;
	storage->mesh_surface_get_vertex_arrays_and_format(s, p_input_mask, false, false, vertices, vertex_format);
	const RD::VertexFormatID *expected_format = pipeline_formats.getptr(p_pipeline);
	if (!expected_format || *expected_format != vertex_format) {
		return false;
	}
	RID indices = storage->mesh_surface_get_index_array(s, 0);
	auto *rd = RD::get_singleton();
	rd->draw_list_bind_render_pipeline(p_draw_list, p_pipeline);
	rd->draw_list_bind_vertex_array(p_draw_list, vertices);
	if (indices.is_valid()) {
		rd->draw_list_bind_index_array(p_draw_list, indices);
	}
	rd->draw_list_draw(p_draw_list, indices.is_valid());
	return true;
}

void SharedGeometryRD::release() {
	ERR_FAIL_COND(!RenderingServer::get_singleton()->is_on_render_thread());
	if (source.is_valid()) {
		active_leases.decrement();
	}
	source.unref();
	mesh = RID();
	surface = -1;
	revision = 0;
	pipeline_formats.clear();
}

SharedGeometryRD::~SharedGeometryRD() {
	// Resource destruction uses RenderingServer's existing thread-safe free path.
	// Only the diagnostic counter is touched here, including off-thread teardown.
	if (source.is_valid()) {
		active_leases.decrement();
	}
}

bool SharedGeometryRD::get_draw_views(uint64_t p_input_mask, RID &r_vertices, RID &r_indices, RD::VertexFormatID &r_format) const {
 void *s = resolve();
 if (!s || p_input_mask == 0 || p_input_mask >= (1ULL << RSE::ARRAY_INDEX)) { return false; }
 auto *storage = RendererRD::MeshStorage::get_singleton();
 if ((storage->mesh_surface_get_format(s) & p_input_mask) != p_input_mask) { return false; }
 storage->mesh_surface_get_vertex_arrays_and_format(s, p_input_mask, false, false, r_vertices, r_format);
 r_indices = storage->mesh_surface_get_index_array(s, 0);
 return r_vertices.is_valid() && r_indices.is_valid();
}

Ref<SharedGeometryRD> SharedGeometryRD::retain_current() const {
 if (!resolve()) { return Ref<SharedGeometryRD>(); }
 Ref<SharedGeometryRD> retained; retained.instantiate();
 retained->source = source; retained->mesh = mesh; retained->surface = surface; retained->revision = revision;
 active_leases.increment();
 return retained;
}
