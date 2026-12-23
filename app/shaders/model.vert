#version 440
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 faceColor; // 面自己的颜色，a 为 0 表示没有
layout(location = 0) out vec3 v_normal; // 观察坐标系
layout(location = 1) out vec4 v_faceColor;

layout(std140, binding = 0) uniform Camera {
    mat4 viewProjection;
    mat4 view;
} camera;

layout(std140, binding = 1) uniform Instance {
    mat4 model;
    vec4 color;
    vec4 highlight;
} instance;

void main()
{
    // 实例矩阵只含旋转、平移和等比缩放，法向可以直接用它变换，长度在片段着色器里归一
    v_normal = (camera.view * (instance.model * vec4(normal, 0.0))).xyz;
    v_faceColor = faceColor;
    gl_Position = camera.viewProjection * (instance.model * vec4(position, 1.0));
}
