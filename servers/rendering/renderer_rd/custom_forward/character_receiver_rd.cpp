#include "character_receiver_rd.h"
#include "character_receiver_shaders.h"
#include "servers/rendering/renderer_rd/storage_rd/material_storage.h"
#include "core/object/class_db.h"
#include "core/io/marshalls.h"

using RD = RenderingDevice;
void CharacterReceiverRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("configure", "device", "scene", "raster", "reference_clip", "material_normals"), &CharacterReceiverRD::configure, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("add_surface", "vertices", "indices", "mask", "normal", "flags"), &CharacterReceiverRD::add_surface);
	ClassDB::bind_method(D_METHOD("add_shared_surface", "geometry", "mask", "normal", "flags"), &CharacterReceiverRD::add_shared_surface);
	ClassDB::bind_method(D_METHOD("draw", "framebuffer", "models", "visible"), &CharacterReceiverRD::draw);
	ClassDB::bind_method(D_METHOD("release"), &CharacterReceiverRD::release);
	ClassDB::bind_method(D_METHOD("set_draw_view", "view", "reference_view"), &CharacterReceiverRD::set_draw_view);
}
void CharacterReceiverRD::set_draw_view(RenderSceneData *p_view, bool p_reference_view) {
	ERR_FAIL_COND(!device || draw_view.is_null());
	PackedByteArray bytes; bytes.resize(144); memset(bytes.ptrw(), 0, bytes.size());
	if (p_view) {
		RendererRD::MaterialStorage::store_camera(p_view->get_cam_projection(), reinterpret_cast<float *>(bytes.ptrw()));
		RendererRD::MaterialStorage::store_transform(p_view->get_cam_transform().affine_inverse(), reinterpret_cast<float *>(bytes.ptrw() + 64));
		encode_uint32(p_reference_view ? 2 : 1, bytes.ptrw() + 128);
	}
	device->buffer_update(draw_view, 0, bytes.size(), bytes.ptr());
}
RID CharacterReceiverRD::keep(RID p_rid) { if (p_rid.is_valid()) { owned.push_back(p_rid); } return p_rid; }
void CharacterReceiverRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device) {
        for (int i = owned.size() - 1; i >= 0; i--) {
            bool invalid_binding = false;
            for (const Surface &surface : surfaces) {
                if (owned[i] == surface.bindings && !device->uniform_set_is_valid(surface.bindings)) { invalid_binding = true; break; }
            }
            if (!invalid_binding) { device->free_rid(owned[i]); }
        }
    }
	owned.clear(); surfaces.clear(); pipelines.clear(); shader = RID(); shared_shader = RID(); scene = RID(); device = nullptr; device_id = ObjectID();
}
CharacterReceiverRD::~CharacterReceiverRD() { release(); }
bool CharacterReceiverRD::configure(RD *p_device, RID p_scene, const PackedByteArray &p_raster, bool p_reference_clip, bool p_material_normals) {
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(p_raster.size() != 128 || p_scene.is_null(), false);
	release(); device = p_device; device_id = device->get_instance_id(); scene = p_scene; material_normals = p_material_normals;
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT;
		String code = i == 0 ? character_receiver_vertex : character_receiver_fragment;
		if (i == 0 && p_reference_clip) { code = code.replace("#version 450", "#version 450\n#define NATIVE_RECEIVER_CLIP"); }
		if (material_normals) { code = code.replace("#version 450", "#version 450\n#define MATERIAL_NORMALS"); }
		String error; stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, code, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); } stages.push_back(stage);
	}
	shader = keep(device->shader_create_from_spirv(stages, "Character receivers"));
	{
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT;
		String code = i == 0 ? character_receiver_vertex : character_receiver_fragment;
		if (i == 0 && p_reference_clip) { code = code.replace("#version 450", "#version 450\n#define NATIVE_RECEIVER_CLIP"); }
		if (material_normals) { code = code.replace("#version 450", "#version 450\n#define MATERIAL_NORMALS"); }
		if (i == 0) { code = code.replace("#version 450", "#version 450\n#define SHARED_CHARACTER_GEOMETRY"); }
		String error; stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, code, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); } stages.push_back(stage);
	}
	shared_shader = keep(device->shader_create_from_spirv(stages, "Character receivers"));
	}

	raster = keep(device->storage_buffer_create(128, p_raster));
	PackedByteArray empty_view; empty_view.resize(144); memset(empty_view.ptrw(), 0, empty_view.size());
	draw_view = keep(device->storage_buffer_create(144, empty_view));
	RD::SamplerState s; s.min_filter = RD::SAMPLER_FILTER_LINEAR; s.mag_filter = RD::SAMPLER_FILTER_LINEAR; s.use_anisotropy = true; s.anisotropy_max = 8; s.max_lod = 1000; s.repeat_u = RD::SAMPLER_REPEAT_MODE_REPEAT; s.repeat_v = RD::SAMPLER_REPEAT_MODE_REPEAT;
	sampler = keep(device->sampler_create(s));
	Vector<RD::VertexAttribute> attrs;
	const int offsets[] = { 0, 16, 28, 40, 48 };
	const RD::DataFormat formats[] = { RD::DATA_FORMAT_R32G32B32A32_SFLOAT, RD::DATA_FORMAT_R32G32B32_SFLOAT, RD::DATA_FORMAT_R32G32B32_SFLOAT, RD::DATA_FORMAT_R32G32_SFLOAT, RD::DATA_FORMAT_R32G32B32A32_SFLOAT };
	for (int i = 0; i < 5; i++) { RD::VertexAttribute a; a.location = i; a.offset = offsets[i]; a.stride = 64; a.format = formats[i]; attrs.push_back(a); }
	vertex_format = device->vertex_format_create(attrs);
	if (shader.is_null() || scene.is_null() || raster.is_null() || sampler.is_null()) { release(); return false; }
	return true;
}
int CharacterReceiverRD::add_surface(const PackedByteArray &p_vertices, const PackedByteArray &p_indices, RID p_mask, RID p_normal, const PackedByteArray &p_flags) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || shader.is_null(), -1);
	ERR_FAIL_COND_V(p_vertices.is_empty() || p_vertices.size() % 64 || p_indices.is_empty() || p_indices.size() % 6 || !device->texture_is_valid(p_mask) || !device->texture_is_valid(p_normal) || p_flags.size() != (material_normals ? 16 : 12) || !pipelines.is_empty(), -1);
	ERR_FAIL_COND_V(decode_uint32(p_flags.ptr()) > 2 || decode_uint32(p_flags.ptr()+4) > 1 || decode_uint32(p_flags.ptr()+8) > 1, -1);
	if (material_normals) { float classification = decode_float(p_flags.ptr() + 12); ERR_FAIL_COND_V(!Math::is_finite(classification) || classification < 0.0f || classification > 1.0f, -1); }
	uint32_t count = p_vertices.size() / 64;
	for (int i = 0; i < p_indices.size(); i += 2) { ERR_FAIL_COND_V(decode_uint16(p_indices.ptr() + i) >= count, -1); }
	Surface s; s.shader = shader; s.format = vertex_format; s.flags = p_flags;
	RID vb = keep(device->vertex_buffer_create(p_vertices.size(), p_vertices)); Vector<RID> buffers; for (int i = 0; i < 5; i++) { buffers.push_back(vb); }
	s.vertices = keep(device->vertex_array_create(count, vertex_format, buffers));
	RID ib = keep(device->index_buffer_create(p_indices.size() / 2, RD::INDEX_BUFFER_FORMAT_UINT16, p_indices)); s.indices = keep(device->index_array_create(ib, 0, p_indices.size() / 2));
	s.model = keep(device->storage_buffer_create(64));
	Vector<RD::Uniform> uniforms;
	for (int i : {1, 2, 4, 5, 6, 7}) {
        RD::Uniform u; u.binding = i;
        if (i == 4 || i == 5) { u.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; u.append_id(sampler); u.append_id(i == 4 ? p_mask : p_normal); }
        else { u.uniform_type = RD::UNIFORM_TYPE_STORAGE_BUFFER; u.append_id(i == 1 ? s.model : i == 2 ? scene : i == 7 ? draw_view : raster); }
        uniforms.push_back(u);
    }
	s.bindings = keep(device->uniform_set_create(uniforms, shader, 0));
	ERR_FAIL_COND_V(s.vertices.is_null() || s.indices.is_null() || s.bindings.is_null(), -1);
	surfaces.push_back(s); return surfaces.size() - 1;
}int CharacterReceiverRD::add_shared_surface(const Ref<SharedGeometryRD> &p_geometry, RID p_mask, RID p_normal, const PackedByteArray &p_flags) {
	ERR_FAIL_COND_V(!device || device != RD::get_singleton() || p_geometry.is_null() || ObjectDB::get_instance(device_id) != device || shader.is_null(), -1);
	ERR_FAIL_COND_V(!device->texture_is_valid(p_mask) || !device->texture_is_valid(p_normal) || p_flags.size() != (material_normals ? 16 : 12) || !pipelines.is_empty(), -1);
	ERR_FAIL_COND_V(decode_uint32(p_flags.ptr()) > 2 || decode_uint32(p_flags.ptr()+4) > 1 || decode_uint32(p_flags.ptr()+8) > 1, -1);
	if (material_normals) { float classification = decode_float(p_flags.ptr() + 12); ERR_FAIL_COND_V(!Math::is_finite(classification) || classification < 0.0f || classification > 1.0f, -1); }
	Surface s; s.shader = shared_shader; s.geometry = p_geometry->retain_current(); s.flags = p_flags;
	ERR_FAIL_COND_V(!p_geometry->get_draw_views(912, s.vertices, s.indices, s.format), -1);
	s.model = keep(device->storage_buffer_create(64));
	Vector<RD::Uniform> uniforms;
	for (int i : {1, 2, 4, 5, 6, 7}) {
        RD::Uniform u; u.binding = i;
        if (i == 4 || i == 5) { u.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; u.append_id(sampler); u.append_id(i == 4 ? p_mask : p_normal); }
        else { u.uniform_type = RD::UNIFORM_TYPE_STORAGE_BUFFER; u.append_id(i == 1 ? s.model : i == 2 ? scene : i == 7 ? draw_view : raster); }
        uniforms.push_back(u);
    }
	s.bindings = keep(device->uniform_set_create(uniforms, shared_shader, 0));
	ERR_FAIL_COND_V(s.vertices.is_null() || s.indices.is_null() || s.bindings.is_null(), -1);
	surfaces.push_back(s); return surfaces.size() - 1;
}
bool CharacterReceiverRD::draw(RID p_framebuffer, const TypedArray<PackedByteArray> &p_models, const PackedByteArray &p_visible) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || shader.is_null(), false);
	ERR_FAIL_COND_V(!device->framebuffer_is_valid(p_framebuffer) || p_models.size() != surfaces.size() || p_visible.size() != surfaces.size(), false);
	for (int i = 0; i < surfaces.size(); i++) { ERR_FAIL_COND_V(surfaces[i].geometry.is_valid() && !surfaces[i].geometry->is_current(), false); PackedByteArray model = p_models[i]; ERR_FAIL_COND_V(model.size() != 64 || !device->uniform_set_is_valid(surfaces[i].bindings), false); }
	int64_t format = device->framebuffer_get_format(p_framebuffer);
	if (!pipelines.has(format)) {
		Vector<RID> pair;
		for (int i = 0; i < surfaces.size(); i++) {
			const auto &flags = surfaces[i].flags; bool hair = decode_uint32(flags.ptr()) == 2; bool geometric = decode_uint32(flags.ptr()+4) != 0;
			RD::PipelineRasterizationState rs; rs.front_face = surfaces[i].geometry.is_valid() ? RD::POLYGON_FRONT_FACE_CLOCKWISE : RD::POLYGON_FRONT_FACE_COUNTER_CLOCKWISE; rs.cull_mode = decode_uint32(flags.ptr()+8) ? RD::POLYGON_CULL_DISABLED : RD::POLYGON_CULL_BACK;
			RD::PipelineDepthStencilState ds; ds.enable_depth_test = true; ds.enable_depth_write = true; ds.depth_compare_operator = RD::COMPARE_OP_GREATER_OR_EQUAL; ds.enable_stencil = true;
            ds.front_op.fail = RD::STENCIL_OP_KEEP; ds.front_op.depth_fail = RD::STENCIL_OP_KEEP; ds.front_op.pass = RD::STENCIL_OP_REPLACE;
            ds.front_op.compare = hair ? RD::COMPARE_OP_GREATER_OR_EQUAL : RD::COMPARE_OP_ALWAYS;
            ds.front_op.reference = geometric ? 52 : 36; ds.front_op.compare_mask = hair ? 16 : 255; ds.front_op.write_mask = hair ? 239 : 255; ds.back_op = ds.front_op;
			RD::PipelineColorBlendState bs; bs.attachments.push_back(RD::PipelineColorBlendState::Attachment());
			RID pipeline = keep(device->render_pipeline_create(surfaces[i].shader, format, surfaces[i].format, RD::RENDER_PRIMITIVE_TRIANGLES, rs, RD::PipelineMultisampleState(), ds, bs));
			ERR_FAIL_COND_V(pipeline.is_null(), false); pair.push_back(pipeline);
		}
		pipelines.insert(format, pair);
	}
	for (int i = 0; i < surfaces.size(); i++) { PackedByteArray model = p_models[i]; ERR_FAIL_COND_V(device->buffer_update(surfaces[i].model, 0, 64, model.ptr()) != OK, false); }
	Vector<Color> clear; clear.push_back(material_normals ? Color(0, 0, 0, 0) : Color(1, 1, 1, 0));
	auto list = device->draw_list_begin(p_framebuffer, RD::DRAW_CLEAR_COLOR_0 | RD::DRAW_CLEAR_DEPTH | RD::DRAW_CLEAR_STENCIL, clear, 0.0f);
	for (int i = 0; i < surfaces.size(); i++) {
		if (!p_visible[i]) { continue; } const auto &s = surfaces[i];
		device->draw_list_bind_render_pipeline(list, pipelines[format][i]);
		device->draw_list_bind_vertex_array(list, s.vertices); device->draw_list_bind_index_array(list, s.indices); device->draw_list_bind_uniform_set(list, s.bindings, 0); device->draw_list_set_push_constant(list, s.flags.ptr(), material_normals ? 16 : 8); device->draw_list_draw(list, true);
	}
	device->draw_list_end(); return true;
}
