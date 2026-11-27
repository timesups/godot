#include "environment_geometry_pass_rd.h"
#include "environment_geometry_shaders.h"
#include "core/object/class_db.h"
#include "core/io/marshalls.h"

using RD = RenderingDevice;

void EnvironmentGeometryPassRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("initialize", "device", "vertices", "uvs", "indices", "unlit"), &EnvironmentGeometryPassRD::initialize);
	ClassDB::bind_method(D_METHOD("draw", "framebuffer", "geometry", "material", "maps", "control"), &EnvironmentGeometryPassRD::draw, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("release"), &EnvironmentGeometryPassRD::release);
}

RID EnvironmentGeometryPassRD::keep(RID p_rid) {
	if (p_rid.is_valid()) { owned.push_back(p_rid); }
	return p_rid;
}

void EnvironmentGeometryPassRD::release() {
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

EnvironmentGeometryPassRD::~EnvironmentGeometryPassRD() { release(); }

bool EnvironmentGeometryPassRD::initialize(RD *p_device, const PackedByteArray &p_vertices, const PackedByteArray &p_uvs, const PackedByteArray &p_indices, bool p_unlit) {
	release();
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(p_vertices.is_empty() || p_vertices.size() % 40 != 0, false);
	uint32_t count = p_vertices.size() / 40;
	ERR_FAIL_COND_V(p_uvs.size() != int64_t(count) * 16 || p_indices.is_empty() || p_indices.size() % 6 != 0, false);
	for (int i = 0; i < p_indices.size(); i += 2) { ERR_FAIL_COND_V(decode_uint16(p_indices.ptr() + i) >= count, false); }
	device = p_device; device_id = p_device->get_instance_id(); unlit = p_unlit;
	Vector<RD::ShaderStageSPIRVData> stages;
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage;
		stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT;
		String error;
		stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, i == 0 ? environment_geometry_vertex : unlit ? environment_geometry_unlit : environment_geometry_fragment, RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); }
		stages.push_back(stage);
	}
	shader = keep(device->shader_create_from_spirv(stages, "Static environment geometry"));
	ERR_FAIL_COND_V(shader.is_null(), false);
	RID vb = keep(device->vertex_buffer_create(p_vertices.size(), p_vertices));
	RID uv = keep(device->vertex_buffer_create(p_uvs.size(), p_uvs));
	Vector<RD::VertexAttribute> attributes;
	Vector<RID> buffers;
	const uint32_t offsets[] = { 0, 12, 24, 0, 8 };
	const uint32_t locations[] = { 0, 1, 2, 4, 5 };
	const RD::DataFormat formats[] = { RD::DATA_FORMAT_R32G32B32_SFLOAT, RD::DATA_FORMAT_R32G32B32_SFLOAT, RD::DATA_FORMAT_R32G32B32A32_SFLOAT, RD::DATA_FORMAT_R32G32_SFLOAT, RD::DATA_FORMAT_R32G32_SFLOAT };
	for (int i = 0; i < 5; i++) {
		RD::VertexAttribute a; a.location = locations[i]; a.offset = offsets[i]; a.format = formats[i]; a.stride = i < 3 ? 40 : 16;
		attributes.push_back(a); buffers.push_back(i < 3 ? vb : uv);
	}
	vertex_format = device->vertex_format_create(attributes);
	vertices = keep(device->vertex_array_create(count, vertex_format, buffers));
	RID ib = keep(device->index_buffer_create(p_indices.size() / 2, RD::INDEX_BUFFER_FORMAT_UINT16, p_indices));
	indices = keep(device->index_array_create(ib, 0, p_indices.size() / 2));
	camera_buffer = keep(device->uniform_buffer_create(320));
	material_buffer = keep(device->uniform_buffer_create(unlit ? 16 : 128));
	Vector<RD::Uniform> uniforms;
	for (int i = 0; i < 2; i++) {
		RD::Uniform u; u.binding = i; u.uniform_type = RD::UNIFORM_TYPE_UNIFORM_BUFFER; u.append_id(i == 0 ? camera_buffer : material_buffer); uniforms.push_back(u);
	}
	globals = keep(device->uniform_set_create(uniforms, shader, 0));
	RD::SamplerState s; s.min_filter = RD::SAMPLER_FILTER_LINEAR; s.mag_filter = RD::SAMPLER_FILTER_LINEAR; s.max_lod = 1000;
	s.repeat_u = RD::SAMPLER_REPEAT_MODE_REPEAT; s.repeat_v = RD::SAMPLER_REPEAT_MODE_REPEAT;
	sampler = keep(device->sampler_create(s));
	return vertices.is_valid() && indices.is_valid() && globals.is_valid() && sampler.is_valid();
}

bool EnvironmentGeometryPassRD::draw(RID p_framebuffer, const PackedByteArray &p_geometry, const PackedByteArray &p_material, const TypedArray<RID> &p_maps, int p_control) {
	ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || shader.is_null(), false);
	ERR_FAIL_COND_V(p_geometry.size() != 320 || p_material.size() != (unlit ? 16 : 128) || p_control < 0 || p_control > 3, false);
	ERR_FAIL_COND_V(!device->framebuffer_is_valid(p_framebuffer), false);
	if (!unlit) {
		ERR_FAIL_COND_V(p_maps.size() != 3, false);
		Vector<RID> next;
		for (int i = 0; i < 3; i++) { RID map = p_maps[i]; ERR_FAIL_COND_V(!device->texture_is_valid(map), false); next.push_back(map); }
		if (next != bound_maps || !device->uniform_set_is_valid(maps_set)) {
			if (maps_set.is_valid() && device->uniform_set_is_valid(maps_set)) { device->free_rid(maps_set); }
			Vector<RD::Uniform> maps;
			for (int i = 0; i < 3; i++) { RD::Uniform u; u.binding = i; u.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; u.append_id(sampler); u.append_id(next[i]); maps.push_back(u); }
			maps_set = device->uniform_set_create(maps, shader, 1); bound_maps = next;
			ERR_FAIL_COND_V(maps_set.is_null(), false);
		}
	}
	auto format = device->framebuffer_get_format(p_framebuffer);
	if (format != framebuffer_format || pipeline.is_null()) {
		if (pipeline.is_valid()) { device->free_rid(pipeline); pipeline = RID(); }
		RD::PipelineRasterizationState raster; raster.front_face = RD::POLYGON_FRONT_FACE_COUNTER_CLOCKWISE; raster.cull_mode = unlit ? RD::POLYGON_CULL_BACK : RD::POLYGON_CULL_DISABLED;
		RD::PipelineDepthStencilState ds; ds.enable_depth_test = true; ds.enable_depth_write = true; ds.depth_compare_operator = RD::COMPARE_OP_GREATER_OR_EQUAL; ds.enable_stencil = true;
		ds.front_op.fail = RD::STENCIL_OP_KEEP; ds.front_op.depth_fail = RD::STENCIL_OP_KEEP; ds.front_op.pass = RD::STENCIL_OP_REPLACE;
		ds.front_op.compare = RD::COMPARE_OP_ALWAYS; ds.front_op.reference = unlit ? 5 : 0; ds.front_op.compare_mask = 255; ds.front_op.write_mask = 255; ds.back_op = ds.front_op;
		pipeline = device->render_pipeline_create(shader, format, vertex_format, RD::RENDER_PRIMITIVE_TRIANGLES, raster, RD::PipelineMultisampleState(), ds, RD::PipelineColorBlendState::create_disabled(5));
		ERR_FAIL_COND_V(pipeline.is_null(), false); framebuffer_format = format;
	}
	ERR_FAIL_COND_V(device->buffer_update(camera_buffer, 0, p_geometry.size(), p_geometry.ptr()) != OK, false);
	ERR_FAIL_COND_V(device->buffer_update(material_buffer, 0, p_material.size(), p_material.ptr()) != OK, false);
	auto list = device->draw_list_begin(p_framebuffer);
	device->draw_list_bind_render_pipeline(list, pipeline); device->draw_list_bind_vertex_array(list, vertices); device->draw_list_bind_index_array(list, indices);
	device->draw_list_bind_uniform_set(list, globals, 0);
	if (!unlit) { device->draw_list_bind_uniform_set(list, maps_set, 1); }
	uint32_t control = p_control; device->draw_list_set_push_constant(list, &control, sizeof(control));
	device->draw_list_draw(list, true); device->draw_list_end();
	return true;
}

void EnvironmentGeometryBufferRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("configure", "device", "size"), &EnvironmentGeometryBufferRD::configure);
	ClassDB::bind_method(D_METHOD("configure_with_depth", "device", "size", "depth"), &EnvironmentGeometryBufferRD::configure_with_depth);
	ClassDB::bind_method(D_METHOD("begin_frame"), &EnvironmentGeometryBufferRD::begin_frame);
	ClassDB::bind_method(D_METHOD("resolve_color_handoff"), &EnvironmentGeometryBufferRD::resolve_color_handoff);
	ClassDB::bind_method(D_METHOD("prepare_lighting"), &EnvironmentGeometryBufferRD::prepare_lighting);
	ClassDB::bind_method(D_METHOD("get_lighting_framebuffer"), &EnvironmentGeometryBufferRD::get_lighting_framebuffer);
	ClassDB::bind_method(D_METHOD("get_background_framebuffer"), &EnvironmentGeometryBufferRD::get_background_framebuffer);
	ClassDB::bind_method(D_METHOD("get_normal_framebuffer"), &EnvironmentGeometryBufferRD::get_normal_framebuffer);
	ClassDB::bind_method(D_METHOD("get_framebuffer"), &EnvironmentGeometryBufferRD::get_framebuffer);
	ClassDB::bind_method(D_METHOD("get_texture", "index"), &EnvironmentGeometryBufferRD::get_texture);
	ClassDB::bind_method(D_METHOD("release"), &EnvironmentGeometryBufferRD::release);
}

bool EnvironmentGeometryBufferRD::configure(RD *p_device, Vector2i p_size) {
	return configure_with_depth(p_device, p_size, RID());
}

bool EnvironmentGeometryBufferRD::configure_with_depth(RD *p_device, Vector2i p_size, RID p_depth) {
	ERR_FAIL_NULL_V(p_device, false);
	ERR_FAIL_COND_V(p_size.x < 1 || p_size.y < 1, false);
	if (p_depth.is_valid()) {
		ERR_FAIL_COND_V(!p_device->texture_is_valid(p_depth), false);
		auto format = p_device->texture_get_format(p_depth);
		ERR_FAIL_COND_V(format.width != uint32_t(p_size.x) || format.height != uint32_t(p_size.y) || format.format != RD::DATA_FORMAT_D32_SFLOAT_S8_UINT || format.samples != RD::TEXTURE_SAMPLES_1 || format.array_layers != 1 || !(format.usage_bits & RD::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) || !(format.usage_bits & RD::TEXTURE_USAGE_SAMPLING_BIT), false);
	}
	if (device == p_device && size == p_size && borrowed_depth == p_depth && p_device->framebuffer_is_valid(framebuffer) && ObjectDB::get_instance(device_id) == device) { return true; }
	release(); device = p_device; device_id = device->get_instance_id(); size = p_size; borrowed_depth = p_depth;
	const RD::DataFormat formats[] = { RD::DATA_FORMAT_B10G11R11_UFLOAT_PACK32, RD::DATA_FORMAT_A2B10G10R10_UNORM_PACK32,
		RD::DATA_FORMAT_A2B10G10R10_UNORM_PACK32, RD::DATA_FORMAT_A2B10G10R10_UNORM_PACK32, RD::DATA_FORMAT_R8G8B8A8_SRGB, RD::DATA_FORMAT_D32_SFLOAT_S8_UINT };
	for (int i = 0; i < 6; i++) {
		RD::TextureFormat format; format.width = size.x; format.height = size.y; format.format = formats[i];
		format.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT |
			(i == 5 ? RD::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : RD::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT);
		if (i == 0) { format.usage_bits |= RD::TEXTURE_USAGE_CAN_COPY_TO_BIT; }
		RID texture = i == 5 && borrowed_depth.is_valid() ? borrowed_depth : device->texture_create(format, RD::TextureView());
		if (texture.is_null()) { release(); return false; }
		textures.push_back(texture);
	}
	framebuffer = device->framebuffer_create(textures);
	if (framebuffer.is_null()) { release(); return false; }
	// 6: generated R32 depth sample, 7: explicit neutral screen visibility,
	// 8: neutral log-SH capsule coefficients for a disconnected B03 producer.
	for (int i = 6; i < 9; i++) {
		RD::TextureFormat f; f.width = i == 8 ? 1 : size.x; f.height = i == 8 ? 1 : size.y;
		f.format = i == 6 ? RD::DATA_FORMAT_R32_SFLOAT : i == 7 ? RD::DATA_FORMAT_R8G8_UNORM : RD::DATA_FORMAT_R16G16B16A16_SFLOAT;
		f.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT | (i == 6 ? RD::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT : 0);
		Vector<Vector<uint8_t>> data;
		if (i != 6) { Vector<uint8_t> bytes; bytes.resize(i == 7 ? int64_t(size.x) * size.y * 2 : 8); memset(bytes.ptrw(), i == 7 ? 255 : 0, bytes.size()); data.push_back(bytes); }
		RID tex = device->texture_create(f, RD::TextureView(), data);
		if (tex.is_null()) { release(); return false; } textures.push_back(tex);
	}
	auto own = [&](RID rid) { if (rid.is_valid()) { auxiliary.push_back(rid); } return rid; };
	Vector<RID> attachments; attachments.push_back(textures[0]); attachments.push_back(textures[5]);
	lighting_framebuffer = own(device->framebuffer_create(attachments));
	attachments.clear(); attachments.push_back(textures[0]); attachments.push_back(textures[1]); attachments.push_back(textures[5]);
	background_framebuffer = own(device->framebuffer_create(attachments));
	attachments.clear(); attachments.push_back(textures[3]); attachments.push_back(textures[5]);
	normal_framebuffer = own(device->framebuffer_create(attachments));
	attachments.clear(); attachments.push_back(textures[6]); depth_framebuffer = own(device->framebuffer_create(attachments));
	if (lighting_framebuffer.is_null() || background_framebuffer.is_null() || normal_framebuffer.is_null() || depth_framebuffer.is_null()) { release(); return false; }
	Vector<RD::ShaderStageSPIRVData> stages;
	const char *sources[] = {
		"#version 450\nvoid main(){vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);gl_Position=vec4(p*2.0-1.0,0,1);}",
		"#version 450\nlayout(set=0,binding=0)uniform sampler2D depth_source;layout(location=0)out float depth;void main(){depth=texelFetch(depth_source,ivec2(gl_FragCoord.xy),0).r;}"
	};
	for (int i = 0; i < 2; i++) {
		RD::ShaderStageSPIRVData stage; stage.shader_stage = i == 0 ? RD::SHADER_STAGE_VERTEX : RD::SHADER_STAGE_FRAGMENT; String error;
		stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, sources[i], RD::SHADER_LANGUAGE_GLSL, &error);
		if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); } stages.push_back(stage);
	}
	RID program = own(device->shader_create_from_spirv(stages, "Environment depth sampling copy"));
	RD::SamplerState sampling; RID sampler = own(device->sampler_create(sampling));
	Vector<RD::Uniform> uniforms; RD::Uniform u; u.binding = 0; u.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; u.append_id(sampler); u.append_id(textures[5]); uniforms.push_back(u);
	depth_set = own(device->uniform_set_create(uniforms, program, 0));
	RD::PipelineRasterizationState raster; raster.cull_mode = RD::POLYGON_CULL_DISABLED;
	depth_pipeline = own(device->render_pipeline_create(program, device->framebuffer_get_format(depth_framebuffer), -1, RD::RENDER_PRIMITIVE_TRIANGLES, raster, RD::PipelineMultisampleState(), RD::PipelineDepthStencilState(), RD::PipelineColorBlendState::create_disabled(1)));
	if (depth_set.is_null() || depth_pipeline.is_null()) { release(); return false; }
	return true;
}

bool EnvironmentGeometryBufferRD::resolve_color_handoff() {
    ERR_FAIL_COND_V(!device || ObjectDB::get_instance(device_id) != device || textures.size() < 9, false);
    if (textures.size() == 9) {
        RD::TextureFormat format = device->texture_get_format(textures[0]);
        RID handoff = device->texture_create(format, RD::TextureView());
        ERR_FAIL_COND_V(handoff.is_null(), false);
        textures.push_back(handoff);
    }
    // Explicit same-format handoff. No filtering, exposure or orientation change.
    Vector3 extent(size.x, size.y, 1);
    ERR_FAIL_COND_V(device->texture_copy(textures[0], textures[9], Vector3(), Vector3(), extent, 0, 0, 0, 0) != OK, false);
    return device->texture_copy(textures[9], textures[0], Vector3(), Vector3(), extent, 0, 0, 0, 0) == OK;
}

void EnvironmentGeometryBufferRD::prepare_lighting() {
	ERR_FAIL_COND(!device || ObjectDB::get_instance(device_id) != device || depth_pipeline.is_null());
	auto list = device->draw_list_begin(depth_framebuffer);
	device->draw_list_bind_render_pipeline(list, depth_pipeline); device->draw_list_bind_uniform_set(list, depth_set, 0);
	device->draw_list_draw(list, false, 1, 3); device->draw_list_end();
}

void EnvironmentGeometryBufferRD::begin_frame() {
	ERR_FAIL_COND(!device || ObjectDB::get_instance(device_id) != device || framebuffer.is_null());
	Vector<Color> clear; clear.resize(5);
	for (int i = 0; i < 5; i++) { clear.write[i] = Color(0, 0, 0, 0); }
	device->draw_list_begin(framebuffer, RD::DRAW_CLEAR_COLOR_ALL | RD::DRAW_CLEAR_DEPTH | RD::DRAW_CLEAR_STENCIL, clear, 0.0f, 0);
	device->draw_list_end();
}

RID EnvironmentGeometryBufferRD::get_texture(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, textures.size(), RID());
	return textures[p_index];
}

void EnvironmentGeometryBufferRD::release() {
	if (device && ObjectDB::get_instance(device_id) == device) {
		for (int i = auxiliary.size() - 1; i >= 0; i--) {
            RID rid = auxiliary[i];
            if ((i < 4 && !device->framebuffer_is_valid(rid)) || (rid == depth_set && !device->uniform_set_is_valid(rid))) { continue; }
            device->free_rid(rid);
        }
		if (device->framebuffer_is_valid(framebuffer)) { device->free_rid(framebuffer); }
		for (int i = textures.size() - 1; i >= 0; i--) { if (textures[i] != borrowed_depth) { device->free_rid(textures[i]); } }
	}
	borrowed_depth = RID(); framebuffer = RID(); textures.clear(); device = nullptr; device_id = ObjectID(); size = Vector2i();
	auxiliary.clear(); normal_framebuffer = RID(); lighting_framebuffer = RID(); background_framebuffer = RID(); depth_framebuffer = RID(); depth_pipeline = RID(); depth_set = RID();
}

EnvironmentGeometryBufferRD::~EnvironmentGeometryBufferRD() { release(); }
