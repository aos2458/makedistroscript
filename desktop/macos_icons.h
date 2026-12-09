/*
 * MochiOS Full macOS Vector Icon Suite (GPLv3)
 * Procedural anti-aliased squircle icons & system glyphs for /dev/fb0:
 *   - Launchpad (3x3 spectrum grid), Finder (classic smiling two-tone face),
 *     Terminal (aluminum bezel + prompt), System Settings (8-tooth gear),
 *     Activity Monitor (ECG telemetry waveform), Notes (amber header + ruled pad),
 *     Calculator (graphite + tangerine keypad), Clock (live analog dial),
 *     Calendar (crimson header + live day), Sketch (artist palette + brush),
 *     About MochiOS (Golden Gate / Mochi emblem), Spotlight (magnifying glass),
 *     Custom .app bundle icon, Finder folders/docs, Menu Bar & Lock glyphs.
 */
#ifndef MOCHI_MACOS_ICONS_H
#define MOCHI_MACOS_ICONS_H

/* ─── Anti-Aliased Geometry & Gradient Primitives ─────────────────────────── */
static inline uint32_t lerp_argb(uint32_t c0, uint32_t c1, float t) {
    if (t <= 0.0f) return c0;
    if (t >= 1.0f) return c1;
    uint32_t r0 = (c0 >> 16) & 0xFFu, g0 = (c0 >> 8) & 0xFFu, b0 = c0 & 0xFFu;
    uint32_t r1 = (c1 >> 16) & 0xFFu, g1 = (c1 >> 8) & 0xFFu, b1 = c1 & 0xFFu;
    uint32_t rr = (uint32_t)((float)r0 + (float)((int)r1 - (int)r0) * t);
    uint32_t gg = (uint32_t)((float)g0 + (float)((int)g1 - (int)g0) * t);
    uint32_t bb = (uint32_t)((float)b0 + (float)((int)b1 - (int)b0) * t);
    return 0xFF000000u | (rr << 16) | (gg << 8) | bb;
}

static void fill_grad_squircle(int x, int y, int sz, int r, uint32_t top_col, uint32_t bot_col) {
    int y0 = y < clip_y0 ? clip_y0 : y;
    int y1 = (y + sz) > clip_y1 ? clip_y1 : (y + sz);
    if (y0 >= y1 || sz <= 0) return;
    float inv_h = (sz > 1) ? (1.0f / (float)(sz - 1)) : 1.0f;
    for (int py = y0; py < y1; py++) {
        int ins = rounded_row_inset(py, y, sz, r);
        int sx0 = x + ins;
        int sx1 = x + sz - ins;
        if (sx0 < clip_x0) sx0 = clip_x0;
        if (sx1 > clip_x1) sx1 = clip_x1;
        if (sx0 >= sx1) continue;
        float t = (float)(py - y) * inv_h;
        uint32_t c = lerp_argb(top_col, bot_col, t);
        /* Subtle top studio gloss lift */
        if (py - y < sz / 3) {
            float gloss = (1.0f - (float)(py - y) / (float)(sz / 3 + 1)) * 0.14f;
            c = lerp_argb(c, 0xFFFFFFFFu, gloss);
        }
        uint32_t *row = &backbuf[py * fb_w];
        for (int px = sx0; px < sx1; px++) row[px] = c;
    }
    /* Crisp luminous macOS icon bevel rim */
    stroke_rounded_rect(x, y, sz, sz, r, 0x58FFFFFFu);
}

static void draw_aa_ring(int cx, int cy, float r_outer, float r_inner, uint32_t col) {
    int pad = (int)ceilf(r_outer) + 1;
    uint8_t base_a = (uint8_t)(col >> 24);
    for (int dy = -pad; dy <= pad; dy++) {
        for (int dx = -pad; dx <= pad; dx++) {
            float d = sqrtf((float)(dx * dx + dy * dy));
            if (d <= r_outer + 0.7f && d >= r_inner - 0.7f) {
                float cov = 1.0f;
                if (d > r_outer - 0.5f) cov = (r_outer + 0.5f - d);
                if (d < r_inner + 0.5f) {
                    float ic = (d - (r_inner - 0.5f));
                    if (ic < cov) cov = ic;
                }
                if (cov < 0.0f) cov = 0.0f;
                if (cov > 1.0f) cov = 1.0f;
                uint8_t a = (uint8_t)((float)base_a * cov);
                if (a > 0) put_px(cx + dx, cy + dy, ((uint32_t)a << 24) | (col & 0x00FFFFFFu));
            }
        }
    }
}

static void draw_thick_line(int x0, int y0, int x1, int y1, int thick, uint32_t col) {
    int dx = x1 - x0, dy = y1 - y0;
    int steps = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    if (steps < 1) steps = 1;
    int rad = thick / 2;
    for (int i = 0; i <= steps; i++) {
        int px = x0 + (dx * i) / steps;
        int py = y0 + (dy * i) / steps;
        if (rad <= 0) put_px(px, py, col);
        else draw_circle(px, py, rad, col);
    }
}

/* ─── Individual macOS App Icon Painters ──────────────────────────────────── */
static void icon_paint_launchpad(int x, int y, int sz) {
    int r = (sz * 24) / 100;
    fill_grad_squircle(x, y, sz, r, 0xFF424A62u, 0xFF202536u);
    static const uint32_t tiles[9] = {
        0xFFFF6B6Bu, 0xFFFFB84Du, 0xFF5CD68Du,
        0xFF4FB3FFu, 0xFF7A7CFFu, 0xFFC56CF0u,
        0xFFFF7EB6u, 0xFF48DBDBu, 0xFFFFD866u
    };
    int pad = sz / 5;
    int gap = (sz >= 48) ? 4 : 3;
    int cell = (sz - pad * 2 - gap * 2) / 3;
    if (cell < 5) cell = 5;
    int gx0 = x + (sz - (cell * 3 + gap * 2)) / 2;
    int gy0 = y + (sz - (cell * 3 + gap * 2)) / 2;
    for (int i = 0; i < 9; i++) {
        int tx = gx0 + (i % 3) * (cell + gap);
        int ty = gy0 + (i / 3) * (cell + gap);
        fill_rounded_rect(tx, ty, cell, cell, cell / 3, tiles[i]);
    }
}

static void icon_paint_finder(int x, int y, int sz) {
    int r = (sz * 24) / 100;
    /* Classic macOS two-tone Finder face: royal blue left + crisp ice-white right */
    int y0 = y < clip_y0 ? clip_y0 : y;
    int y1 = (y + sz) > clip_y1 ? clip_y1 : (y + sz);
    float inv_h = (sz > 1) ? (1.0f / (float)(sz - 1)) : 1.0f;
    for (int py = y0; py < y1; py++) {
        int ins = rounded_row_inset(py, y, sz, r);
        int sx0 = x + ins;
        int sx1 = x + sz - ins;
        if (sx0 < clip_x0) sx0 = clip_x0;
        if (sx1 > clip_x1) sx1 = clip_x1;
        if (sx0 >= sx1) continue;
        float t = (float)(py - y) * inv_h;
        uint32_t left_c  = lerp_argb(0xFF47A6FFu, 0xFF1560D4u, t);
        uint32_t right_c = lerp_argb(0xFFF6FAFFu, 0xFFD0E3FCu, t);
        /* Curved nose ridge slightly right of center */
        int split = x + (sz * 53) / 100 - (int)(sinf(t * 3.14159f) * (float)sz * 0.08f);
        if (t > 0.52f && t < 0.62f) split += sz / 12;
        uint32_t *row = &backbuf[py * fb_w];
        for (int px = sx0; px < sx1; px++) {
            row[px] = (px < split) ? left_c : right_c;
        }
    }
    /* Eyes */
    int ey = y + (sz * 34) / 100;
    int eh = sz / 7; if (eh < 4) eh = 4;
    int ew = sz / 14; if (ew < 2) ew = 2;
    fill_rounded_rect(x + (sz * 28) / 100, ey, ew, eh, 1, 0xFF17223Bu);
    fill_rounded_rect(x + (sz * 68) / 100, ey, ew, eh, 1, 0xFF17223Bu);
    /* Classic macOS Finder smile arc */
    int scx = x + sz / 2, scy = y + (sz * 54) / 100;
    float srad = (float)sz * 0.27f;
    for (int deg = 28; deg <= 152; deg += 4) {
        float ang = (float)deg * 0.01745329f;
        int sx = scx + (int)(cosf(ang) * srad);
        int sy = scy + (int)(sinf(ang) * srad * 0.75f);
        draw_circle(sx, sy, (sz >= 48) ? 1 : 1, 0xFF17223Bu);
    }
    stroke_rounded_rect(x, y, sz, sz, r, 0x62FFFFFFu);
}

static void icon_paint_terminal(int x, int y, int sz) {
    int r = (sz * 24) / 100;
    fill_grad_squircle(x, y, sz, r, 0xFFDADEE6u, 0xFF8C94A6u);
    int b = (sz >= 48) ? 4 : 3;
    fill_rounded_rect(x + b, y + b, sz - b * 2, sz - b * 2, r > b ? r - b : 4, 0xFF161822u);
    /* Crisp > prompt chevron */
    int px = x + (sz * 24) / 100;
    int py = y + (sz * 34) / 100;
    int arm = (sz * 16) / 100;
    draw_thick_line(px, py, px + arm, py + arm / 2, 2, 0xFFF6FAFFu);
    draw_thick_line(px + arm, py + arm / 2, px, py + arm, 2, 0xFFF6FAFFu);
    /* Glowing Golden Gate / mint underscore cursor */
    int ux = px + arm + 5;
    int uy = py + arm - 1;
    fill_rounded_rect(ux, uy, (sz * 20) / 100, (sz >= 48) ? 3 : 2, 1, 0xFFF6B966u);
}

static void icon_paint_settings(int x, int y, int sz) {
    int r = (sz * 24) / 100;
    fill_grad_squircle(x, y, sz, r, 0xFF9EA6B8u, 0xFF565E70u);
    int cx = x + sz / 2, cy = y + sz / 2;
    /* 8 gear teeth */
    float tr = (float)sz * 0.33f;
    int tooth_r = (sz >= 48) ? 4 : 3;
    for (int i = 0; i < 8; i++) {
        float ang = (float)i * 0.78539816f;
        int tx = cx + (int)(cosf(ang) * tr);
        int ty = cy + (int)(sinf(ang) * tr);
        draw_circle(tx, ty, tooth_r, 0xFFE8EDF6u);
    }
    /* Concentric metallic gear body */
    draw_circle(cx, cy, (sz * 29) / 100, 0xFFE8EDF6u);
    draw_circle(cx, cy, (sz * 21) / 100, 0xFF3E4554u);
    /* Spokes */
    for (int i = 0; i < 3; i++) {
        float ang = (float)i * 2.0943951f - 1.5707963f;
        int sx = cx + (int)(cosf(ang) * (float)sz * 0.21f);
        int sy = cy + (int)(sinf(ang) * (float)sz * 0.21f);
        draw_thick_line(cx, cy, sx, sy, 2, 0xFFD4DBE8u);
    }
    draw_circle(cx, cy, (sz * 9) / 100, 0xFFF4F7FCu);
    draw_circle(cx, cy, (sz * 4) / 100, 0xFF2D3340u);
}

static void icon_paint_monitor(int x, int y, int sz) {
    int r = (sz * 24) / 100;
    fill_grad_squircle(x, y, sz, r, 0xFF25323Cu, 0xFF101920u);
    /* Subtle telemetry grid lines */
    for (int g = 1; g <= 3; g++) {
        fill_rect(x + 5, y + (sz * g) / 4, sz - 10, 1, 0x2648D6A8u);
    }
    /* Crisp emerald ECG heartbeat pulse */
    int mid = y + (sz * 54) / 100;
    int p0x = x + (sz * 12) / 100;
    int p1x = x + (sz * 34) / 100;
    int p2x = x + (sz * 44) / 100;
    int p3x = x + (sz * 55) / 100;
    int p4x = x + (sz * 65) / 100;
    int p5x = x + (sz * 88) / 100;
    uint32_t ecg = 0xFF3EF2A4u;
    draw_thick_line(p0x, mid, p1x, mid, 2, ecg);
    draw_thick_line(p1x, mid, p2x, y + (sz * 22) / 100, 2, ecg);
    draw_thick_line(p2x, y + (sz * 22) / 100, p3x, y + (sz * 78) / 100, 2, ecg);
    draw_thick_line(p3x, y + (sz * 78) / 100, p4x, mid, 2, ecg);
    draw_thick_line(p4x, mid, p5x, mid, 2, ecg);
}

static void icon_paint_notes(int x, int y, int sz) {
    int r = (sz * 24) / 100;
    fill_grad_squircle(x, y, sz, r, 0xFFFFFDF7u, 0xFFEFECE2u);
    /* Golden amber macOS Notes header band */
    int hh = (sz * 28) / 100;
    set_clip(x, y, sz, hh);
    fill_grad_squircle(x, y, sz, r, 0xFFFFC947u, 0xFFE69D14u);
    reset_clip();
    fill_rect(x + 2, y + hh, sz - 4, 1, 0x88C88414u);
    /* Ruled paper lines */
    for (int i = 0; i < 3; i++) {
        int ly = y + hh + (sz * (18 + i * 18)) / 100;
        if (ly < y + sz - 5) fill_rect(x + 7, ly, sz - 14, 1, 0x44888078u);
    }
    stroke_rounded_rect(x, y, sz, sz, r, 0x55FFFFFFu);
}

static void icon_paint_calc(int x, int y, int sz) {
    int r = (sz * 24) / 100;
    fill_grad_squircle(x, y, sz, r, 0xFF424552u, 0xFF23252Eu);
    /* Dark display strip */
    int pad = sz / 7;
    int disp_h = (sz * 22) / 100;
    fill_rounded_rect(x + pad, y + pad, sz - pad * 2, disp_h, 3, 0xFF14161Cu);
    /* 3x3 key grid with tangerine right column */
    int gy = y + pad + disp_h + 3;
    int gw = sz - pad * 2;
    int gh = (y + sz - pad) - gy;
    int cw = (gw - 4) / 3;
    int ch = (gh - 4) / 3;
    if (cw < 4) cw = 4;
    if (ch < 4) ch = 4;
    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 3; col++) {
            uint32_t bc = (col == 2) ? 0xFFFF9500u : 0xFF9EA3B0u;
            fill_rounded_rect(x + pad + col * (cw + 2), gy + row * (ch + 2), cw, ch, 2, bc);
        }
    }
}

static void icon_paint_clock(int x, int y, int sz) {
    int r = (sz * 24) / 100;
    fill_grad_squircle(x, y, sz, r, 0xFF2B2E3Au, 0xFF13151Cu);
    int cx = x + sz / 2, cy = y + sz / 2;
    int cr = (sz * 38) / 100;
    draw_circle(cx, cy, cr, 0xFFFAF9F5u);
    /* 4 cardinal ticks */
    int tk = cr - 3;
    put_px(cx, cy - tk, 0xFF252834u); put_px(cx, cy + tk, 0xFF252834u);
    put_px(cx - tk, cy, 0xFF252834u); put_px(cx + tk, cy, 0xFF252834u);
    /* Live hands */
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    int hr = t ? (t->tm_hour % 12) : 10;
    int mn = t ? t->tm_min : 10;
    int sc = t ? t->tm_sec : 30;
    float ah = ((float)hr + (float)mn / 60.0f) * 0.5235988f - 1.5707963f;
    float am = (float)mn * 0.1047198f - 1.5707963f;
    float as = (float)sc * 0.1047198f - 1.5707963f;
    draw_thick_line(cx, cy, cx + (int)(cosf(ah) * (float)cr * 0.52f), cy + (int)(sinf(ah) * (float)cr * 0.52f), 2, 0xFF191C24u);
    draw_thick_line(cx, cy, cx + (int)(cosf(am) * (float)cr * 0.74f), cy + (int)(sinf(am) * (float)cr * 0.74f), 2, 0xFF191C24u);
    draw_thick_line(cx, cy, cx + (int)(cosf(as) * (float)cr * 0.80f), cy + (int)(sinf(as) * (float)cr * 0.80f), 1, 0xFFE0533Cu);
    draw_circle(cx, cy, 2, 0xFFE0533Cu);
}

static void icon_paint_calendar(int x, int y, int sz) {
    int r = (sz * 24) / 100;
    fill_grad_squircle(x, y, sz, r, 0xFFFFFFFFu, 0xFFE8ECF2u);
    int hh = (sz * 30) / 100;
    set_clip(x, y, sz, hh);
    fill_grad_squircle(x, y, sz, r, 0xFFEF544Au, 0xFFC9342Cu);
    reset_clip();
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    int day = t ? t->tm_mday : 9;
    char dstr[16];
    snprintf(dstr, sizeof(dstr), "%d", day);
    int dw = ui_text_width(dstr);
    draw_text(x + (sz - dw) / 2, y + hh + ((sz - hh) - FONT_H) / 2 - 1, dstr, 0xFF1C1E26u);
    stroke_rounded_rect(x, y, sz, sz, r, 0x55FFFFFFu);
}

static void icon_paint_sketch(int x, int y, int sz) {
    int r = (sz * 24) / 100;
    fill_grad_squircle(x, y, sz, r, 0xFFFFF6EBu, 0xFFEEDCC8u);
    /* Paint palette dabs */
    int cx = x + sz / 2, cy = y + sz / 2;
    draw_circle(cx, cy, (sz * 34) / 100, 0xFFFFFFFFu);
    static const uint32_t dabs[5] = {
        0xFFE0533Cu, 0xFFF6B966u, 0xFF42C994u, 0xFF458CFFu, 0xFF9E64F2u
    };
    float dr = (float)sz * 0.21f;
    int dot_r = (sz >= 48) ? 4 : 3;
    for (int i = 0; i < 5; i++) {
        float ang = -2.6f + (float)i * 0.92f;
        draw_circle(cx + (int)(cosf(ang) * dr), cy + (int)(sinf(ang) * dr), dot_r, dabs[i]);
    }
    /* Diagonal wooden brush */
    draw_thick_line(x + (sz * 54) / 100, y + (sz * 58) / 100, x + (sz * 82) / 100, y + (sz * 24) / 100, 2, 0xFF8C5A34u);
    draw_circle(x + (sz * 50) / 100, y + (sz * 62) / 100, 3, 0xFFE0533Cu);
}

static void icon_paint_about(int x, int y, int sz) {
    int r = (sz * 24) / 100;
    /* Golden Gate sunset sky + iconic International Orange bridge towers */
    fill_grad_squircle(x, y, sz, r, 0xFF282E4Cu, 0xFFE0533Cu);
    /* Setting sun glow */
    draw_circle(x + sz / 2, y + (sz * 58) / 100, (sz * 18) / 100, 0x99FFD084u);
    /* Bay water band */
    int wy = y + (sz * 68) / 100;
    fill_rect(x + 3, wy, sz - 6, sz - (wy - y) - 3, 0xCC182038u);
    /* Golden Gate twin towers + deck + main suspension cable */
    int t1x = x + (sz * 30) / 100;
    int t2x = x + (sz * 70) / 100;
    int ttop = y + (sz * 26) / 100;
    int deck = y + (sz * 62) / 100;
    uint32_t bridge = 0xFFFF7A52u;
    fill_rect(t1x - 1, ttop, 3, wy - ttop + 2, bridge);
    fill_rect(t2x - 1, ttop, 3, wy - ttop + 2, bridge);
    fill_rect(x + 4, deck, sz - 8, 2, 0xFFFFB27Au);
    /* Main catenary cable */
    for (int px = x + 4; px < x + sz - 4; px++) {
        float u = (float)(px - t1x) / (float)(t2x - t1x);
        int cy;
        if (px < t1x) {
            float k = (float)(t1x - px) / (float)(t1x - (x + 4) + 1);
            cy = ttop + (int)(k * k * (float)(deck - ttop));
        } else if (px > t2x) {
            float k = (float)(px - t2x) / (float)((x + sz - 4) - t2x + 1);
            cy = ttop + (int)(k * k * (float)(deck - ttop));
        } else {
            float d = (u - 0.5f) * 2.0f;
            cy = deck - 3 - (int)(d * d * (float)(deck - ttop - 2));
        }
        put_px(px, cy, 0xFFFFCE8Au);
        put_px(px, cy + 1, 0xCCFF7A52u);
    }
    stroke_rounded_rect(x, y, sz, sz, r, 0x62FFD8B4u);
}

static void icon_paint_spotlight(int x, int y, int sz) {
    int r = (sz * 24) / 100;
    fill_grad_squircle(x, y, sz, r, 0xFF3E68D8u, 0xFF1F3888u);
    int cx = x + (sz * 44) / 100;
    int cy = y + (sz * 44) / 100;
    float ro = (float)sz * 0.24f;
    draw_aa_ring(cx, cy, ro, ro - ((sz >= 48) ? 3.2f : 2.6f), 0xFFFFFFFFu);
    int hx0 = cx + (int)(ro * 0.72f);
    int hy0 = cy + (int)(ro * 0.72f);
    int hx1 = x + (sz * 78) / 100;
    int hy1 = y + (sz * 78) / 100;
    draw_thick_line(hx0, hy0, hx1, hy1, (sz >= 48) ? 4 : 3, 0xFFFFFFFFu);
}

static void draw_macos_app_icon(int app_idx, int x, int y, int sz) {
    switch (app_idx) {
        case -1:           icon_paint_launchpad(x, y, sz); break;
        case -2:           icon_paint_spotlight(x, y, sz); break;
        case APP_TERMINAL: icon_paint_terminal(x, y, sz);  break;
        case APP_FILES:    icon_paint_finder(x, y, sz);    break;
        case APP_SYSTEM:   icon_paint_about(x, y, sz);     break;
        case APP_NOTES:    icon_paint_notes(x, y, sz);     break;
        case APP_CALC:     icon_paint_calc(x, y, sz);      break;
        case APP_SETTINGS: icon_paint_settings(x, y, sz);  break;
        case APP_MONITOR:  icon_paint_monitor(x, y, sz);   break;
        case APP_CLOCK:    icon_paint_clock(x, y, sz);     break;
        case APP_CALENDAR: icon_paint_calendar(x, y, sz);  break;
        case APP_SKETCH:   icon_paint_sketch(x, y, sz);    break;
        default:           icon_paint_about(x, y, sz);     break;
    }
}

static void draw_custom_bundle_icon(int x, int y, int sz, uint32_t col, const char *glyph) {
    int r = (sz * 24) / 100;
    uint32_t top = lerp_argb(col, 0xFFFFFFFFu, 0.22f);
    uint32_t bot = lerp_argb(col, 0xFF0A0C14u, 0.25f);
    fill_grad_squircle(x, y, sz, r, top, bot);
    int gw = ui_text_width(glyph);
    draw_text(x + (sz - gw) / 2, y + (sz - FONT_H) / 2, glyph, COL_TEXT_HI);
}

/* ─── Crisp Mini Vector Icons for Menu Bar, Finder & Lock Screen ──────────── */
static void draw_menubar_emblem(int cx, int cy) {
    /* Stylized Golden Gate / Mochi bridge-arch emblem in menu bar */
    draw_circle(cx, cy, 7, (wall_theme == 0) ? 0xFFE0533Cu : COL_SAKURA);
    fill_rect(cx - 3, cy - 3, 2, 7, 0xFFFFF4E6u);
    fill_rect(cx + 2, cy - 3, 2, 7, 0xFFFFF4E6u);
    fill_rect(cx - 5, cy + 2, 11, 1, 0xFFFFD084u);
}

static void draw_menubar_search_icon(int x, int y, uint32_t col) {
    draw_aa_ring(x + 6, y + 6, 5.2f, 3.4f, col);
    draw_thick_line(x + 10, y + 10, x + 13, y + 13, 2, col);
}

static void draw_menubar_cc_icon(int x, int y, uint32_t col) {
    /* Classic macOS Control Center dual toggle switches */
    fill_rounded_rect(x, y + 1, 14, 5, 2, (col & 0x00FFFFFFu) | 0x55000000u);
    stroke_rounded_rect(x, y + 1, 14, 5, 2, col);
    draw_circle(x + 3, y + 3, 2, col);
    fill_rounded_rect(x, y + 8, 14, 5, 2, (col & 0x00FFFFFFu) | 0x55000000u);
    stroke_rounded_rect(x, y + 8, 14, 5, 2, col);
    draw_circle(x + 11, y + 10, 2, col);
}

static void draw_mini_folder_icon(int x, int y, bool is_app_bundle) {
    uint32_t top = is_app_bundle ? 0xFFE0533Cu : 0xFF66B8FFu;
    uint32_t bot = is_app_bundle ? 0xFFB83824u : 0xFF2B7CE0u;
    fill_rounded_rect(x, y + 1, 7, 4, 1, top);
    fill_rounded_rect(x, y + 3, 15, 11, 2, bot);
    fill_rect(x + 1, y + 4, 13, 2, top);
}

static void draw_mini_doc_icon(int x, int y, bool is_link) {
    uint32_t body = is_link ? 0xFF7FDAD4u : 0xFFD8DEEBu;
    fill_rounded_rect(x + 2, y + 1, 11, 13, 2, body);
    fill_rect(x + 4, y + 5, 7, 1, 0xFF424A60u);
    fill_rect(x + 4, y + 8, 7, 1, 0xFF424A60u);
    fill_rect(x + 4, y + 11, 5, 1, 0xFF424A60u);
}

static void draw_padlock_icon(int cx, int cy, uint32_t col) {
    draw_aa_ring(cx, cy - 5, 6.0f, 4.0f, col);
    fill_rounded_rect(cx - 8, cy - 3, 16, 12, 3, col);
    draw_circle(cx, cy + 2, 2, 0xFF161A29u);
}

#endif /* MOCHI_MACOS_ICONS_H */
