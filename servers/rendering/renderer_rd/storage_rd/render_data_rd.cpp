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
	ClassDB::bind_method(D_METHOD("custom_forward_set_display_texture", "texture"), &RenderDataRD::custom_forward_set_display_texture);
	ClassDB::bind_method(D_METHOD("custom_forward_set_transparent_framebuffer", "framebuffer"), &RenderDataRD::custom_forward_set_transparent_framebuffer);
	ClassDB::bind_method(D_METHOD("custom_forward_after_transparent_priority", "priority", "callback"), &RenderDataRD::custom_forward_after_transparent_priority);
}
