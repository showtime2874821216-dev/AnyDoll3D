/* uni_gl_shaders.h: GLSL 300 es / 330 core anime MToon cel-shading, outline, backdrop, and floor shaders. */
#ifndef ANYDOLL_UNI_GL_SHADERS_H
#define ANYDOLL_UNI_GL_SHADERS_H

static const char *const UNI_GL_HDR_ES3 =
    "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n";

static const char *const UNI_GL_HDR_GL33 =
    "#version 330 core\n";

/* Fullscreen studio gradient backdrop */
static const char *const UNI_VS_BG =
    "out vec2 v_uv;\n"
    "void main() {\n"
    "    int id = gl_VertexID;\n"
    "    vec2 p = vec2(float((id << 1) & 2), float(id & 2));\n"
    "    v_uv = p;\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.9999, 1.0);\n"
    "}\n";

static const char *const UNI_FS_BG =
    "in vec2 v_uv;\n"
    "uniform vec4 u_bg_top;\n"
    "uniform vec4 u_bg_bot;\n"
    "layout(location=0) out vec4 frag_color;\n"
    "void main() {\n"
    "    float t = clamp(v_uv.y, 0.0, 1.0);\n"
    "    vec3 col = mix(u_bg_bot.rgb, u_bg_top.rgb, smoothstep(0.0, 1.0, t));\n"
    "    /* Subtle studio radial vignette glow behind character */\n"
    "    float d = length((v_uv - vec2(0.5, 0.52)) * vec2(1.0, 1.35));\n"
    "    col += vec3(0.05, 0.07, 0.11) * exp(-d * d * 4.5) * u_bg_top.a;\n"
    "    frag_color = vec4(col, u_bg_top.a);\n"
    "}\n";

/* Soft ground contact shadow disk */
static const char *const UNI_VS_FLOOR =
    "uniform mat4 u_vp;\n"
    "uniform float u_floor_y;\n"
    "out vec2 v_xz;\n"
    "const vec2 Q[6] = vec2[6](\n"
    "    vec2(-0.85,-0.85), vec2(0.85,-0.85), vec2(0.85,0.85),\n"
    "    vec2(-0.85,-0.85), vec2(0.85,0.85), vec2(-0.85,0.85));\n"
    "void main() {\n"
    "    vec2 xz = Q[gl_VertexID % 6];\n"
    "    v_xz = xz;\n"
    "    gl_Position = u_vp * vec4(xz.x, u_floor_y, xz.y, 1.0);\n"
    "}\n";

static const char *const UNI_FS_FLOOR =
    "in vec2 v_xz;\n"
    "uniform vec4 u_floor_col;\n"
    "layout(location=0) out vec4 frag_color;\n"
    "void main() {\n"
    "    float r = length(v_xz * vec2(1.35, 1.65));\n"
    "    float shadow = exp(-r * r * 5.2) * 0.42;\n"
    "    float ring = smoothstep(0.54, 0.56, r) * (1.0 - smoothstep(0.56, 0.585, r)) * 0.16;\n"
    "    float a = clamp(shadow + ring, 0.0, 0.65) * u_floor_col.a;\n"
    "    if (a < 0.002) discard;\n"
    "    vec3 c = mix(vec3(0.02, 0.03, 0.06), u_floor_col.rgb, ring / max(shadow + ring, 1e-4));\n"
    "    frag_color = vec4(c, a);\n"
    "}\n";

/* Skinned surface vertex shader (CPU-skinned pos + normal + static UV) */
static const char *const UNI_VS_SURF =
    "layout(location=0) in vec3 a_pos;\n"
    "layout(location=1) in vec3 a_nrm;\n"
    "layout(location=2) in vec2 a_uv;\n"
    "uniform mat4 u_vp;\n"
    "out vec3 v_wpos;\n"
    "out vec3 v_wnrm;\n"
    "out vec2 v_uv;\n"
    "void main() {\n"
    "    v_wpos = a_pos;\n"
    "    v_wnrm = a_nrm;\n"
    "    v_uv = a_uv;\n"
    "    gl_Position = u_vp * vec4(a_pos, 1.0);\n"
    "}\n";

/* Anime MToon / Cel Fragment Shader */
static const char *const UNI_FS_TOON =
    "in vec3 v_wpos;\n"
    "in vec3 v_wnrm;\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D t_base;\n"
    "uniform vec3 u_cam_pos;\n"
    "uniform vec3 u_light_dir;\n"
    "uniform vec4 u_base_color;\n"
    "uniform vec4 u_shade_color;\n"
    "uniform vec4 u_rim_color;   /* rgb + strength */\n"
    "uniform vec4 u_emission;    /* rgb + rim_power */\n"
    "uniform vec4 u_shading;     /* shift, toony, alpha_cutoff, alpha_mode */\n"
    "uniform vec4 u_flags;       /* is_face, is_hair, is_eye, has_tex */\n"
    "layout(location=0) out vec4 frag_color;\n"
    "vec3 srgb_oetf(vec3 c) {\n"
    "    c = clamp(c, vec3(0.0), vec3(1.0));\n"
    "    return vec3(\n"
    "        c.x <= 0.0031308 ? c.x * 12.92 : 1.055 * pow(max(c.x, 1e-7), 1.0/2.4) - 0.055,\n"
    "        c.y <= 0.0031308 ? c.y * 12.92 : 1.055 * pow(max(c.y, 1e-7), 1.0/2.4) - 0.055,\n"
    "        c.z <= 0.0031308 ? c.z * 12.92 : 1.055 * pow(max(c.z, 1e-7), 1.0/2.4) - 0.055);\n"
    "}\n"
    "void main() {\n"
    "    vec4 tex = u_flags.w > 0.5 ? texture(t_base, v_uv) : vec4(1.0);\n"
    "    float alpha = tex.a * u_base_color.a;\n"
    "    if (u_shading.w > 0.5 && u_shading.w < 1.5 && alpha < u_shading.z) discard;\n"
    "    if (u_shading.w > 1.5 && alpha < 0.01) discard;\n"
    "    vec3 N = normalize(v_wnrm) * (gl_FrontFacing ? 1.0 : -1.0);\n"
    "    vec3 V = normalize(u_cam_pos - v_wpos);\n"
    "    vec3 L = normalize(u_light_dir);\n"
    "    /* Face-safe soft normal bias avoids harsh shadows across anime noses/cheeks */\n"
    "    vec3 Nl = u_flags.x > 0.5 ? normalize(mix(N, vec3(N.x * 0.45, 0.25, max(N.z, 0.55)), 0.42)) : N;\n"
    "    float ndl = dot(Nl, L);\n"
    "    float toony = clamp(u_shading.y, 0.05, 0.98);\n"
    "    float feather = max((1.0 - toony) * 0.55, 0.025);\n"
    "    float ramp = smoothstep(u_shading.x - feather, u_shading.x + feather, ndl);\n"
    "    vec3 lit_alb = tex.rgb * u_base_color.rgb;\n"
    "    vec3 shd_alb = tex.rgb * u_shade_color.rgb;\n"
    "    /* Subtle bounce ambient lift in shadows */\n"
    "    vec3 col = mix(shd_alb * 0.96, lit_alb * 1.04, ramp);\n"
    "    /* Hair angel-ring specular highlight */\n"
    "    if (u_flags.y > 0.5) {\n"
    "        vec3 H = normalize(L + V);\n"
    "        float ring = pow(clamp(dot(N, H), 0.0, 1.0), 18.0) * smoothstep(0.0, 0.3, ndl);\n"
    "        col += lit_alb * ring * 0.32;\n"
    "    } else if (u_flags.x < 0.5 && u_flags.z < 0.5) {\n"
    "        vec3 H = normalize(L + V);\n"
    "        float sp = pow(clamp(dot(N, H), 0.0, 1.0), 28.0) * ramp * 0.14;\n"
    "        col += vec3(sp);\n"
    "    }\n"
    "    /* Anime Fresnel Rim Light */\n"
    "    float fres = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), max(u_emission.a, 1.5));\n"
    "    float rim_mask = smoothstep(-0.2, 0.65, ndl) * 0.75 + 0.25;\n"
    "    col += u_rim_color.rgb * (fres * u_rim_color.a * rim_mask);\n"
    "    col += u_emission.rgb;\n"
    "    /* Soft filmic rolloff to keep pastel highlights crisp */\n"
    "    col = col / (vec3(1.0) + max(col - vec3(0.85), vec3(0.0)) * 0.45);\n"
    "    frag_color = vec4(srgb_oetf(col), u_shading.w > 1.5 ? alpha : 1.0);\n"
    "}\n";

/* Inverted-Hull Anime Outline Shader */
static const char *const UNI_VS_OUTLINE =
    "layout(location=0) in vec3 a_pos;\n"
    "layout(location=1) in vec3 a_nrm;\n"
    "layout(location=2) in vec2 a_uv;\n"
    "uniform mat4 u_vp;\n"
    "uniform vec3 u_cam_pos;\n"
    "uniform float u_outline_w;\n"
    "out vec2 v_uv;\n"
    "void main() {\n"
    "    v_uv = a_uv;\n"
    "    float dist = distance(u_cam_pos, a_pos);\n"
    "    float w = u_outline_w * clamp(dist * 0.48, 0.45, 2.2);\n"
    "    vec3 p = a_pos + normalize(a_nrm) * w;\n"
    "    gl_Position = u_vp * vec4(p, 1.0);\n"
    "}\n";

static const char *const UNI_FS_OUTLINE =
    "in vec2 v_uv;\n"
    "uniform sampler2D t_base;\n"
    "uniform vec4 u_outline_col;\n"
    "uniform vec4 u_flags;\n"
    "uniform vec4 u_shading;\n"
    "layout(location=0) out vec4 frag_color;\n"
    "void main() {\n"
    "    vec4 tex = u_flags.w > 0.5 ? texture(t_base, v_uv) : vec4(1.0);\n"
    "    if (u_shading.w > 0.5 && tex.a < u_shading.z) discard;\n"
    "    vec3 c = mix(u_outline_col.rgb, tex.rgb * u_outline_col.rgb * 0.55, 0.45);\n"
    "    frag_color = vec4(c, 1.0);\n"
    "}\n";

#endif /* ANYDOLL_UNI_GL_SHADERS_H */
