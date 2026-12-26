#version 440
// 选中零件被挡住的部分透出的颜色，与 model.vert 一起用。深浅由管线的混合常量决定，不算光照。
// 三个输入和 uniform 块都与 model.frag 一致：只声明用到的输入，Direct3D 11 上寄存器会错位
layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec4 v_faceColor;
layout(location = 2) in vec2 v_clip; // 到剖切面的有向距离；顶点是否保留（1 或 0）
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 1) uniform Instance {
    mat4 model;
    vec4 color;     // 实例的底色；a 是面色的权重，按零件区分时为 0
    vec4 highlight; // 选中时的颜色；没有选中时 a 为 0
    vec4 capColor;  // 这里不用，各着色器里的声明要一致
} instance;

void main()
{
    // 与 model.frag 相同，第二个条件去掉贴着剖切面、整个被切掉的三角形在边缘漏出的点
    if (v_clip.x < 0.0 || v_clip.y <= 0.0) {
        discard;
    }
    fragColor = vec4(instance.highlight.rgb, 1.0);
}
