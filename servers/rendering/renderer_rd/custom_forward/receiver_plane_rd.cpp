#include "receiver_plane_rd.h"
#include "receiver_plane_shaders.h"
#include "core/object/class_db.h"
#include "core/io/marshalls.h"
using RD = RenderingDevice;
void ReceiverPlaneRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("initialize", "device", "vertices", "indices"), &ReceiverPlaneRD::initialize);
	ClassDB::bind_method(D_METHOD("draw", "framebuffer", "delta"), &ReceiverPlaneRD::draw);
	ClassDB::bind_method(D_METHOD("release"), &ReceiverPlaneRD::release);
}
RID ReceiverPlaneRD::keep(RID p_rid) { if (p_rid.is_valid()) { owned.push_back(p_rid); } return p_rid; }
void ReceiverPlaneRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device) { for (int i = owned.size() - 1; i >= 0; i--) { device->free_rid(owned[i]); } }
	owned.clear(); pipelines.clear(); shader = RID(); vertices = RID(); indices = RID(); device = nullptr; device_id = ObjectID();
}
ReceiverPlaneRD::~ReceiverPlaneRD() { release(); }
bool ReceiverPlaneRD::initialize(RD *p_device, const PackedByteArray &p_vertices, const PackedByteArray &p_indices) {
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(p_vertices.is_empty() || p_vertices.size() % 48 || p_indices.is_empty() || p_indices.size() % 6, false);
	uint32_t count = p_vertices.size() / 48;
	for (int i = 0; i < p_indices.size(); i += 2) { ERR_FAIL_COND_V(decode_uint16(p_indices.ptr() + i) >= count, false); }
	release(); device = p_device; device_id = device->get_instance_id();
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT; String error;
		stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, i == 0 ? receiver_plane_vertex : receiver_plane_fragment, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); } stages.push_back(stage);
	}
	shader = keep(device->shader_create_from_spirv(stages, "Reference receiver plane"));
	RD::VertexAttribute a; a.location = 0; a.offset = 0; a.stride = 48; a.format = RD::DATA_FORMAT_R32G32B32A32_SFLOAT; Vector<RD::VertexAttribute> attrs; attrs.push_back(a); vertex_format = device->vertex_format_create(attrs);
	RID vb = keep(device->vertex_buffer_create(p_vertices.size(), p_vertices)); Vector<RID> buffers; buffers.push_back(vb); vertices = keep(device->vertex_array_create(count, vertex_format, buffers));
	RID ib = keep(device->index_buffer_create(p_indices.size() / 2, RD::INDEX_BUFFER_FORMAT_UINT16, p_indices)); indices = keep(device->index_array_create(ib, 0, p_indices.size() / 2));
	if (shader.is_null() || vertices.is_null() || indices.is_null()) { release(); return false; } return true;
}
bool ReceiverPlaneRD::draw(RID p_framebuffer, const PackedByteArray &p_delta) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || shader.is_null(), false);
	ERR_FAIL_COND_V(!device->framebuffer_is_valid(p_framebuffer) || p_delta.size() != 64, false);
	int64_t format = device->framebuffer_get_format(p_framebuffer);
	if (!pipelines.has(format)) {
		RD::PipelineRasterizationState rs; rs.front_face = RD::POLYGON_FRONT_FACE_COUNTER_CLOCKWISE; rs.cull_mode = RD::POLYGON_CULL_BACK;
		RD::PipelineDepthStencilState ds; ds.enable_depth_test = true; ds.enable_depth_write = true; ds.depth_compare_operator = RD::COMPARE_OP_GREATER_OR_EQUAL; ds.enable_stencil = true;
		ds.front_op.fail = RD::STENCIL_OP_KEEP; ds.front_op.depth_fail = RD::STENCIL_OP_KEEP; ds.front_op.pass = RD::STENCIL_OP_REPLACE; ds.front_op.compare = RD::COMPARE_OP_ALWAYS; ds.front_op.reference = 5; ds.front_op.compare_mask = 255; ds.front_op.write_mask = 255; ds.back_op = ds.front_op;
		RID pipeline = keep(device->render_pipeline_create(shader, format, vertex_format, RD::RENDER_PRIMITIVE_TRIANGLES, rs, RD::PipelineMultisampleState(), ds, RD::PipelineColorBlendState::create_disabled(1))); ERR_FAIL_COND_V(pipeline.is_null(), false); pipelines.insert(format, pipeline);
	}
	auto list = device->draw_list_begin(p_framebuffer); device->draw_list_bind_render_pipeline(list, pipelines[format]); device->draw_list_bind_vertex_array(list, vertices); device->draw_list_bind_index_array(list, indices); device->draw_list_set_push_constant(list, p_delta.ptr(), 64); device->draw_list_draw(list, true); device->draw_list_end(); return true;
}
