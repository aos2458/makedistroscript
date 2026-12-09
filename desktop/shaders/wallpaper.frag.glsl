#version 300 es
/*
 * MochiOS Compositor — Golden Gate Edition Procedural Wallpaper Shader (GPLv3)
 * Renders San Francisco Bay sunset sky, Marin Headlands ridges, Pacific Bay water
 * shimmer, coastal fog, Art-Deco Golden Gate Bridge towers & catenary cables,
 * and triangular-PDF dither to prevent 8-bit gradient banding.
 */
precision highp float;

in vec2 v_uv;
in vec2 v_frag_px;

uniform vec2 u_resolution;
uniform float u_time;

out vec4 fragColor;

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main() {
    float nx = v_uv.x;
    float ny = v_uv.y;
    vec3 col;

    if (ny < 0.64) {
        float sy = ny / 0.64;
        float sy2 = sy * sy;
        col.r = (18.0 + 98.0 * sy + 112.0 * sy2 * sy) / 255.0;
        col.g = (24.0 + 46.0 * sy + 88.0 * sy2 * sy) / 255.0;
        col.b = (58.0 + 36.0 * sin(sy * 3.14159265) - 18.0 * sy2) / 255.0;

        vec2 sd = vec2((nx - 0.50) * 1.55, (ny - 0.55) * 2.10);
        float sun_halo = exp(-(sd.x * sd.x * 3.8 + sd.y * sd.y * 6.5));
        float sun_core = exp(-(sd.x * sd.x * 34.0 + sd.y * sd.y * 56.0));
        col += sun_halo * vec3(95.0, 56.0, 22.0) / 255.0;
        col += sun_core * vec3(110.0, 94.0, 58.0) / 255.0;

        float cloud = sin(nx * 7.5 + ny * 4.0 + u_time * 0.08) * sin(nx * 3.1 - ny * 8.5);
        float cdy = (ny - 0.34) * 6.0;
        float cband = exp(-(cdy * cdy)) * (cloud * 0.5 + 0.5);
        col += cband * vec3(36.0, 18.0, 20.0) / 255.0;

        float hill_l = 0.545 + 0.045 * sin(nx * 9.0) + 0.030 * cos(nx * 19.0);
        float hill_r = 0.565 + 0.032 * sin(nx * 11.0 + 1.4);
        float vx = (nx - 0.50) * 4.2;
        float valley = exp(-(vx * vx)) * 0.065;
        float ridge = ((nx < 0.50) ? hill_l : hill_r) + valley;
        if (ny > ridge) {
            float hd = clamp((ny - ridge) * 14.0, 0.0, 1.0);
            col = mix(col, vec3(26.0, 20.0, 38.0) / 255.0, hd * 0.70);
        }
    } else {
        float wy = (ny - 0.64) / 0.36;
        col = vec3(
            (46.0 * (1.0 - wy * 0.65) + 14.0) / 255.0,
            (38.0 * (1.0 - wy * 0.55) + 18.0) / 255.0,
            (64.0 * (1.0 - wy * 0.42) + 28.0) / 255.0
        );
        float ripple = 0.55 + 0.45 * sin(ny * 170.0 + sin(nx * 26.0 + u_time * 0.6) * 2.2);
        float sx = (nx - 0.50) * (6.5 - wy * 2.4);
        float sp = exp(-(sx * sx)) * (1.0 - wy * 0.45);
        col += sp * ripple * vec3(142.0, 82.0, 34.0) / 255.0;

        float t1x = (nx - 0.28) * 42.0;
        float t2x = (nx - 0.72) * 42.0;
        float tr1 = exp(-(t1x * t1x)) * (1.0 - wy * 0.6) * ripple;
        float tr2 = exp(-(t2x * t2x)) * (1.0 - wy * 0.6) * ripple;
        col += (tr1 + tr2) * vec3(74.0, 24.0, 16.0) / 255.0;
    }

    float fdy = (ny - 0.63) * 18.0;
    float fog = exp(-(fdy * fdy)) * (0.45 + 0.55 * (sin(nx * 6.2 + u_time * 0.1) * 0.5 + 0.5));
    col += fog * vec3(32.0, 26.0, 28.0) / 255.0;

    /* Golden Gate Bridge Art-Deco twin towers, deck & catenary cables */
    const float t1 = 0.28;
    const float t2 = 0.72;
    const float t_top = 0.22;
    const float deck_y = 0.585;
    bool is_bridge = false;
    float rim_sun = 0.0;

    for (int ti = 0; ti < 2; ti++) {
        float tx = (ti == 0) ? t1 : t2;
        float adx = abs(nx - tx);
        if (ny >= t_top && ny <= 0.655) {
            float step_w = (ny < 0.30) ? 0.011 : ((ny < 0.42) ? 0.014 : 0.017);
            float leg_off = step_w * 0.62;
            bool in_leg = abs(adx - leg_off) < 0.0046;
            bool in_brace = (adx < step_w) &&
                (abs(ny - 0.245) < 0.010 || abs(ny - 0.355) < 0.009 ||
                 abs(ny - 0.465) < 0.009 || abs(ny - 0.565) < 0.008);
            if (in_leg || in_brace) {
                is_bridge = true;
                float sun_side = (ti == 0) ? (nx - tx) : (tx - nx);
                if (sun_side > 0.0) rim_sun = 1.0;
            }
        }
    }

    if (abs(ny - deck_y) < 0.0085) {
        is_bridge = true;
        if (ny < deck_y) rim_sun = 0.7;
    }

    float cable_y;
    if (nx < t1) {
        float u = (t1 - nx) / t1;
        cable_y = t_top + u * u * (deck_y - t_top);
    } else if (nx > t2) {
        float u = (nx - t2) / (1.0 - t2);
        cable_y = t_top + u * u * (deck_y - t_top);
    } else {
        float u = (nx - 0.50) / (0.50 - t1);
        cable_y = t_top + (1.0 - u * u) * ((deck_y - 0.038) - t_top);
    }
    if (abs(ny - cable_y) < 0.0042) {
        is_bridge = true;
        rim_sun = 0.85;
    }
    if (ny > cable_y && ny < deck_y && nx > 0.04 && nx < 0.96) {
        if (fract(nx * 56.0) < 0.09) {
            is_bridge = true;
            rim_sun = 0.35;
        }
    }
    if (is_bridge) {
        col = vec3(168.0 + rim_sun * 72.0, 48.0 + rim_sun * 44.0, 34.0 + rim_sun * 22.0) / 255.0;
    }

    float n = hash12(v_frag_px) + hash12(v_frag_px + vec2(17.0, 31.0)) - 1.0;
    col = clamp(col + n * (1.2 / 255.0), 0.0, 1.0);
    fragColor = vec4(col, 1.0);
}
