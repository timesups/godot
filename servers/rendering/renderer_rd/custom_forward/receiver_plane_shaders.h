#pragma once
static const char *receiver_plane_vertex = R"RPSHADER(#version 450
layout(location=0) in vec4 reference_clip;
layout(push_constant) uniform Draw { mat4 delta; } draw;
void main() { gl_Position=reference_clip+draw.delta*reference_clip; }
)RPSHADER";
static const char *receiver_plane_fragment = R"RPSHADER(#version 450
layout(location=0) out vec4 normal;
void main() { normal=vec4(0.5,0.5,1,0); }
)RPSHADER";
