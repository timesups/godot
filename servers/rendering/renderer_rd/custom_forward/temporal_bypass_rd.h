#pragma once
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

// Explicit no-history resolve. All inputs are borrowed; only the current output is owned.
// Frame/history descriptors are reserved metadata and never bound to the bypass shader.
class TemporalBypassRD : public RefCounted {
 GDCLASS(TemporalBypassRD, RefCounted);
 RenderingDevice *device = nullptr;
 ObjectID device_id;
 Vector<RID> owned;
 RID input, output, pipeline, uniform_set;
 Vector2i size;
 Dictionary frame;
 RID history[3], current_depth, current_motion;
 String reset_reason = "initial";
 int64_t reset_serial = 0;
 RID keep(RID p_rid);
 static void _bind_methods();
public:
 bool configure(RenderingDevice *p_device, RID p_current_color);
 bool set_frame(Projection p_current, Projection p_previous, Vector2 p_current_jitter, Vector2 p_previous_jitter, Vector3 p_current_origin, Vector3 p_previous_origin);
 void set_current_auxiliary(RID p_depth, RID p_motion);
 void set_history_inputs(RID p_color, RID p_depth, RID p_motion);
 void reset_history(String p_reason);
 Dictionary get_state() const;
 bool render();
 RID get_texture() const { return output; }
 void release();
 ~TemporalBypassRD();
};
