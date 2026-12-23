#version 440
layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec4 v_faceColor; // 面自己的颜色，a 为 0 表示没有
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 1) uniform Instance {
    mat4 model;
    vec4 color;     // 实例的底色；a 是面色的权重，按零件区分时为 0
    vec4 highlight; // 选中时的颜色；没有选中时 a 为 0
} instance;

// 观察坐标系里从表面指向光源，略偏左上：等轴测下上、前、右三个面依次变暗，都不会太黑
const vec3 kLightDirection = vec3(-0.15, 0.30, 0.94);
const float kAmbient = 0.35;

void main()
{
    // 取绝对值：个别面的法向可能朝内，不应因此变黑
    float diffuse = abs(dot(normalize(v_normal), normalize(kLightDirection)));
    vec3 base = mix(instance.color.rgb, v_faceColor.rgb, v_faceColor.a * instance.color.a);
    vec3 surface = mix(base, instance.highlight.rgb, instance.highlight.a);
    fragColor = vec4(surface * mix(kAmbient, 1.0, diffuse), 1.0);
}
