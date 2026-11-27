/**************************************************************************/
/*  render_data_rd.cpp                                                    */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "render_data_rd.h"

#include "core/object/class_db.h"

#include "servers/rendering/rendering_device.h"
#include "servers/rendering/renderer_rd/custom_forward/scene_shader_custom_forward.h"
#include "servers/rendering/renderer_rd/uniform_set_cache_rd.h"
#include "core/io/marshalls.h"

RenderDataRD::~RenderDataRD() {
	if (RD::get_singleton()) { for (RID buffer : custom_parameter_buffers) { RD::get_singleton()->free_rid(buffer); } }
}

void RenderDataRD::custom_forward_set_material_textures(RID p_material, const Dictionary &p_textures, const Dictionary &p_parameters) {
	ERR_FAIL_COND(!collecting_transparent_callbacks);
	using Material = RendererSceneRenderImplementation::SceneShaderCustomForward::MaterialData;
	auto *material = static_cast<Material *>(RendererRD::MaterialStorage::get_singleton()->material_get_data(p_material, RendererRD::MaterialStorage::SHADER_TYPE_3D));
	ERR_FAIL_NULL(material);
	auto *shader = material->shader_data;
	ERR_FAIL_COND(!shader || shader->version.is_null());
	ERR_FAIL_COND(!p_parameters.is_empty() && !shader->ubo_size);
	LocalVector<RD::Uniform> uniforms;
	if (shader->ubo_size) {
		RID buffer = material->get_parameter_buffer(true);
		if (!p_parameters.is_empty()) {
			Vector<uint8_t> bytes = material->get_parameter_data(true);
			Array keys = p_parameters.keys();
			for (int index = 0; index < keys.size(); index++) {
				Variant key = keys[index];
				const auto *uniform = shader->uniforms.getptr(StringName(key));
				ERR_FAIL_COND(!uniform || uniform->type != ShaderLanguage::TYPE_BOOL || uniform->order < 0);
				ERR_FAIL_INDEX(uniform->order, shader->ubo_offsets.size());
				ERR_FAIL_COND(p_parameters[key].get_type() != Variant::BOOL);
				uint32_t offset = shader->ubo_offsets[uniform->order];
				ERR_FAIL_COND(offset + 4 > uint32_t(bytes.size()));
				encode_uint32(bool(p_parameters[key]) ? 1 : 0, bytes.ptrw() + offset);
			}
			buffer = RD::get_singleton()->uniform_buffer_create(bytes.size(), bytes);
			custom_parameter_buffers.push_back(buffer);
		}
		uniforms.push_back(RD::Uniform(RD::UNIFORM_TYPE_UNIFORM_BUFFER, 0, Vector<RID>({ buffer })));
	}
	int matched = 0;
	for (int i = 0, k = 0; i < shader->texture_uniforms.size(); i++) {
		const auto &entry = shader->texture_uniforms[i];
		int count = MAX(1, entry.array_size);
		RD::Uniform uniform;
		uniform.uniform_type = RD::UNIFORM_TYPE_TEXTURE;
		uniform.binding = 1 + k;
		bool replace = p_textures.has(entry.name);
		ERR_FAIL_COND(replace && count != 1);
		if (replace) { matched++; }
		for (int j = 0; j < count; j++, k++) {
			ERR_FAIL_INDEX(k, material->get_texture_cache().size());
			RID texture = replace ? RID(p_textures[entry.name]) : material->get_texture_cache()[k];
			ERR_FAIL_COND(!RD::get_singleton()->texture_is_valid(texture));
			uniform.append_id(texture);
		}
		uniforms.push_back(uniform);
	}
	ERR_FAIL_COND(matched != p_textures.size());
	RID shader_rid = RendererSceneRenderImplementation::SceneShaderCustomForward::get_singleton()->shader.version_get_shader(shader->version, 0);
	RID set = UniformSetCacheRD::get_singleton()->get_cache_vec(shader_rid, 3, uniforms);
	ERR_FAIL_COND(!RD::get_singleton()->uniform_set_is_valid(set));
	custom_material_sets[p_material] = set;
}

void RenderDataRD::custom_forward_set_transparent_framebuffer(RID p_framebuffer) {
	ERR_FAIL_COND(!collecting_transparent_callbacks);
	ERR_FAIL_COND(!RD::get_singleton()->framebuffer_is_valid(p_framebuffer));
	transparent_framebuffer = p_framebuffer;
}

void RenderDataRD::custom_forward_set_display_texture(RID p_texture) {
	ERR_FAIL_COND(render_buffers.is_null());
	RD *rd = RD::get_singleton();
	ERR_FAIL_COND(!rd->texture_is_valid(p_texture));
	RD::TextureFormat format = rd->texture_get_format(p_texture);
	ERR_FAIL_COND(format.texture_type != RD::TEXTURE_TYPE_2D || format.samples != RD::TEXTURE_SAMPLES_1);
	ERR_FAIL_COND(format.format != RD::DATA_FORMAT_R8G8B8A8_UNORM);
	ERR_FAIL_COND(!(format.usage_bits & RD::TEXTURE_USAGE_SAMPLING_BIT));
	ERR_FAIL_COND(Vector2i(format.width, format.height) != render_buffers->get_internal_size());
	custom_display_texture = p_texture;
}

void RenderDataRD::_bind_methods() {
	ClassDB::bind_method(D_METHOD("custom_forward_set_material_textures", "material", "textures", "parameters"), &RenderDataRD::custom_forward_set_material_textures, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("custom_forward_set_display_texture", "texture"), &RenderDataRD::custom_forward_set_display_texture);
	ClassDB::bind_method(D_METHOD("custom_forward_set_transparent_framebuffer", "framebuffer"), &RenderDataRD::custom_forward_set_transparent_framebuffer);
	ClassDB::bind_method(D_METHOD("custom_forward_after_transparent_priority", "priority", "callback"), &RenderDataRD::custom_forward_after_transparent_priority);
}
