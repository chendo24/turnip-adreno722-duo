#version 450
layout(push_constant) uniform P { vec4 c; int loops; } p;
layout(location = 0) out vec4 result;
void main()
{
    vec4 v = p.c;
    for (int i = 0; i < p.loops; i++)
        v = fract(v * 1.37 + gl_FragCoord.xyxy * 0.0131);
    result = v;
}
