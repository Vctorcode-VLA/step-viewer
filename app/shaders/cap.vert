#version 440
// 剖切面上的矩形，与 model.frag 一起画出截面。输出和两个 uniform 块都与 model.vert 一致
layout(location = 0) in vec3 position; // 场景坐标
layout(location = 0) out vec3 v_normal; // 观察坐标系
layout(location = 1) out vec4 v_faceColor;
layout(location = 2) out vec2 v_clip;

layout(std140, binding = 0) uniform Camera {
    mat4 viewProjection;
    mat4 view;
    vec4 clipPlane;
} camera;

layout(std140, binding = 1) uniform Instance {
    mat4 model;
    vec4 color;
    vec4 highlight;
    vec4 capColor; // 截面的颜色（rgb）
} instance;

void main()
{
    v_normal = (camera.view * vec4(camera.clipPlane.xyz, 0.0)).xyz;
    v_faceColor = vec4(instance.capColor.rgb, 1.0);
    v_clip = vec2(0.0, 1.0); // 矩形就在剖切面上，不能被舍入误差丢掉
    gl_Position = camera.viewProjection * vec4(position, 1.0);
}
