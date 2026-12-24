#version 440
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 faceColor; // 面自己的颜色，a 为 0 表示没有
layout(location = 0) out vec3 v_normal; // 观察坐标系
layout(location = 1) out vec4 v_faceColor;
layout(location = 2) out vec2 v_clip; // 到剖切面的有向距离；顶点是否保留（1 或 0）

layout(std140, binding = 0) uniform Camera {
    mat4 viewProjection;
    mat4 view;
    vec4 clipPlane; // 场景坐标；保留 dot(xyz, p) + w >= 0 的一侧。没有剖切时是 (0, 0, 0, 1)
} camera;

layout(std140, binding = 1) uniform Instance {
    mat4 model;
    vec4 color;
    vec4 highlight;
    vec4 capColor;
} instance;

void main()
{
    // 实例矩阵只含旋转、平移和等比缩放，法向可以直接用它变换，长度在片段着色器里归一
    v_normal = (camera.view * (instance.model * vec4(normal, 0.0))).xyz;
    v_faceColor = faceColor;
    vec4 scenePosition = instance.model * vec4(position, 1.0);
    float distance = dot(camera.clipPlane.xyz, scenePosition.xyz) + camera.clipPlane.w;
    v_clip = vec2(distance, distance < 0.0 ? 0.0 : 1.0);
    gl_Position = camera.viewProjection * scenePosition;
}
