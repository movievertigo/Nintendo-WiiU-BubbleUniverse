#version 150 core

in vec2 pos;
in vec2 uv_in;
out vec2 uv_out;

void main()
{
    gl_Position = vec4(pos, 0.0, 1.0);
    uv_out = uv_in;
}
