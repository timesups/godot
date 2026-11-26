#include "temporal_bypass_rd.h"
#include "core/object/class_db.h"
using RD = RenderingDevice;
void TemporalBypassRD::_bind_methods() {
 ClassDB::bind_method(D_METHOD("configure", "device", "current_color"), &TemporalBypassRD::configure);
 ClassDB::bind_method(D_METHOD("set_frame", "current", "previous", "current_jitter", "previous_jitter", "current_origin", "previous_origin"), &TemporalBypassRD::set_frame);
 ClassDB::bind_method(D_METHOD("set_current_auxiliary", "depth", "motion"), &TemporalBypassRD::set_current_auxiliary);
 ClassDB::bind_method(D_METHOD("set_history_inputs", "color", "depth", "motion"), &TemporalBypassRD::set_history_inputs);
 ClassDB::bind_method(D_METHOD("reset_history", "reason"), &TemporalBypassRD::reset_history);
 ClassDB::bind_method(D_METHOD("get_state"), &TemporalBypassRD::get_state);
 ClassDB::bind_method(D_METHOD("get_texture"), &TemporalBypassRD::get_texture);
 ClassDB::bind_method(D_METHOD("render"), &TemporalBypassRD::render);
 ClassDB::bind_method(D_METHOD("release"), &TemporalBypassRD::release);
}
RID TemporalBypassRD::keep(RID p_rid) { if (p_rid.is_valid()) { owned.push_back(p_rid); } return p_rid; }
void TemporalBypassRD::reset_history(String p_reason) {
 for (RID &r : history) { r = RID(); }
 reset_reason = p_reason; reset_serial++;
}
void TemporalBypassRD::set_current_auxiliary(RID p_depth, RID p_motion) { current_depth = p_depth; current_motion = p_motion; }
void TemporalBypassRD::set_history_inputs(RID p_color, RID p_depth, RID p_motion) {
 history[0] = p_color; history[1] = p_depth; history[2] = p_motion;
}
bool TemporalBypassRD::set_frame(Projection p_current, Projection p_previous, Vector2 p_current_jitter, Vector2 p_previous_jitter, Vector3 p_current_origin, Vector3 p_previous_origin) {
 for (int i = 0; i < 4; i++) { if (!p_current[i].is_finite() || !p_previous[i].is_finite()) { return false; } }
 if (!p_current_jitter.is_finite() || !p_previous_jitter.is_finite() || !p_current_origin.is_finite() || !p_previous_origin.is_finite()) { return false; }
 frame["current_view_projection"] = p_current; frame["previous_view_projection"] = p_previous;
 frame["current_jitter_uv"] = p_current_jitter; frame["previous_jitter_uv"] = p_previous_jitter;
 frame["current_origin"] = p_current_origin; frame["previous_origin"] = p_previous_origin;
 return true;
}
Dictionary TemporalBypassRD::get_state() const {
 Dictionary d = frame.duplicate(true);
 d["current_depth"] = current_depth; d["current_motion"] = current_motion;
 d["size"] = size; d["history_valid"] = false; d["history_output"] = RID();
 d["history_color"] = history[0]; d["history_depth"] = history[1]; d["history_motion"] = history[2];
 d["reset_reason"] = reset_reason; d["reset_serial"] = reset_serial;
 d["history_weight"] = 0.0; d["bypass"] = true;
 return d;
}
void TemporalBypassRD::release() {
 if (device && ObjectDB::get_instance(device_id) == device) {
  for (int i = owned.size() - 1; i >= 0; i--) {
   if (owned[i] != uniform_set || device->uniform_set_is_valid(uniform_set)) { device->free_rid(owned[i]); }
  }
 }
 owned.clear(); device = nullptr; device_id = ObjectID(); input = output = pipeline = uniform_set = RID(); size = Vector2i(); frame.clear(); current_depth = current_motion = RID(); reset_history("release");
}
TemporalBypassRD::~TemporalBypassRD() { release(); }
bool TemporalBypassRD::configure(RD *p_device, RID p_current_color) {
 if (!p_device || !p_device->texture_is_valid(p_current_color)) { return false; }
 auto f = p_device->texture_get_format(p_current_color);
 if (!f.width || !f.height || f.texture_type != RD::TEXTURE_TYPE_2D || f.samples != RD::TEXTURE_SAMPLES_1 || f.depth != 1 || f.array_layers != 1 || !(f.usage_bits & RD::TEXTURE_USAGE_SAMPLING_BIT) || (f.format != RD::DATA_FORMAT_B10G11R11_UFLOAT_PACK32 && f.format != RD::DATA_FORMAT_R16G16B16A16_SFLOAT)) { return false; }
 if (device == p_device && ObjectDB::get_instance(device_id) == device && input == p_current_color && device->uniform_set_is_valid(uniform_set)) { return true; }
 release(); device = p_device; device_id = device->get_instance_id(); input = p_current_color; size = Vector2i(f.width, f.height); reset_history("configure");
 RD::TextureFormat target; target.width = f.width; target.height = f.height; target.format = RD::DATA_FORMAT_R16G16B16A16_SFLOAT;
 target.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
 output = keep(device->texture_create(target, RD::TextureView()));
 const char *source = R"GLSL(#version 450
layout(local_size_x=8,local_size_y=8) in;
layout(set=0,binding=0) uniform sampler2D current_color;
layout(set=0,binding=1,rgba16f) uniform writeonly image2D result;
void main() {
 ivec2 p=ivec2(gl_GlobalInvocationID.xy);
 if(any(greaterThanEqual(p,imageSize(result)))) return;
 imageStore(result,p,vec4(texelFetch(current_color,p,0).rgb,0.0));
}
)GLSL";
 String error; RD::ShaderStageSPIRVData stage; stage.shader_stage = RD::SHADER_STAGE_COMPUTE;
 stage.spirv = device->shader_compile_spirv_from_source(stage.shader_stage, source, RD::SHADER_LANGUAGE_GLSL, &error);
 if (!error.is_empty() || stage.spirv.is_empty()) { release(); ERR_FAIL_V_MSG(false, error); }
 Vector<RD::ShaderStageSPIRVData> stages; stages.push_back(stage);
 RID shader = keep(device->shader_create_from_spirv(stages, "Temporal current-frame bypass"));
 pipeline = keep(device->compute_pipeline_create(shader));
 RID sampler = keep(device->sampler_create(RD::SamplerState()));
 Vector<RD::Uniform> u; RD::Uniform c; c.binding = 0; c.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE; c.append_id(sampler); c.append_id(input); u.push_back(c);
 RD::Uniform o; o.binding = 1; o.uniform_type = RD::UNIFORM_TYPE_IMAGE; o.append_id(output); u.push_back(o);
 uniform_set = keep(device->uniform_set_create(u, shader, 0));
 if (output.is_null() || pipeline.is_null() || uniform_set.is_null()) { release(); return false; }
 return true;
}
bool TemporalBypassRD::render() {
 if (!device || ObjectDB::get_instance(device_id) != device || !device->uniform_set_is_valid(uniform_set)) { return false; }
 auto list = device->compute_list_begin(); device->compute_list_bind_compute_pipeline(list, pipeline); device->compute_list_bind_uniform_set(list, uniform_set, 0);
 device->compute_list_dispatch(list, (size.x + 7) / 8, (size.y + 7) / 8, 1); device->compute_list_end(); return true;
}
