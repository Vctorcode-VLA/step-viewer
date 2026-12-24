#version 440
layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec4 v_faceColor; // 面自己的颜色，a 为 0 表示没有
layout(location = 2) in vec2 v_clip;      // 到剖切面的有向距离；顶点是否保留（1 或 0）
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 1) uniform Instance {
    mat4 model;
    vec4 color;     // 实例的底色；a 是面色的权重，按零件区分时为 0
    vec4 highlight; // 选中时的颜色；没有选中时 a 为 0
    vec4 capColor;  // 这里不用，各着色器里的声明要一致
} instance;

// 观察坐标系里从表面指向光源，略偏左上：等轴测下上、前、右三个面依次变暗，都不会太黑
const vec3 kLightDirection = vec3(-0.15, 0.30, 0.94);
const float kAmbient = 0.35;

void main()
{
    // 多重采样时像素中心可能在三角形外面，距离会外推到保留的一侧：贴着剖切面、整个被切掉的三角形
    // 就会在边缘漏出零星的点。这样的三角形三个顶点都是 0，插值或外推的结果也是 0
    if (v_clip.x < 0.0 || v_clip.y <= 0.0) {
        discard;
    }
    // 取绝对值：个别面的法向可能朝内，不应因此变黑
    float diffuse = abs(dot(normalize(v_normal), normalize(kLightDirection)));
    vec3 base = mix(instance.color.rgb, v_faceColor.rgb, v_faceColor.a * instance.color.a);
    vec3 surface = mix(base, instance.highlight.rgb, instance.highlight.a);
    fragColor = vec4(surface * mix(kAmbient, 1.0, diffuse), 1.0);
}
