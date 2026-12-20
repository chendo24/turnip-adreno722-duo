// SPDX-License-Identifier: MIT
#version 450
layout(push_constant) uniform Fill { uint rgba; } fill;
layout(location = 0) out vec4 result;
void main()
{
    result = unpackUnorm4x8(fill.rgba);
}
