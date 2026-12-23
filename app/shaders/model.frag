#version 440
layout(location = 0) in vec3 v_normal;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 1) uniform Instance {
    mat4 model;
    vec4 color;
} instance;

// 观察坐标系里从表面指向光源，略偏左上：等轴测下上、前、右三个面依次变暗，都不会太黑
const vec3 kLightDirection = vec3(-0.15, 0.30, 0.94);
const float kAmbient = 0.35;

void main()
{
    // 取绝对值：个别面的法向可能朝内，不应因此变黑
    float diffuse = abs(dot(normalize(v_normal), normalize(kLightDirection)));
    fragColor = vec4(instance.color.rgb * mix(kAmbient, 1.0, diffuse), 1.0);
}
