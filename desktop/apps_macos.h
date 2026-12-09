/*
 * MochiOS Starter Applications Suite (GPLv3)
 * Included by mochi-desktop.c:
 *   - Activity Monitor (live /proc CPU, RAM, and process table + kill)
 *   - System Settings (Appearance/Glass, Fonts, Wallpaper, About)
 *   - Clock & Stopwatch (analog face, digital clock, stopwatch, countdown timer)
 *   - Calendar (live monthly grid with Prev/Today/Next navigation)
 *   - Sketch / Paint (interactive drawing canvas with brushes & colors)
 */
#ifndef MOCHI_APPS_MACOS_H
#define MOCHI_APPS_MACOS_H

/* ─── Toast Notification & Custom App Count State ─────────────────────────── */
static char toast_msg[96] = "";
static time_t toast_until = 0;
static int custom_app_count = 0;

static void show_toast(const char *msg) {
    if (!msg) return;
    snprintf(toast_msg, sizeof(toast_msg), "%.95s", msg);
    toast_until = time(NULL) + 3;
    mark_dirty_full();
}

/* ─── Wallpaper Theme Names (5 Procedural Themes — Golden Gate Default) ──── */
#define WALL_THEME_COUNT 5
static const char *wall_theme_names[WALL_THEME_COUNT] = {
    "Golden Gate", "Twilight Sakura", "Midnight Ocean", "Aurora Mint", "Obsidian Rose"
};
static const char *wall_theme_short[WALL_THEME_COUNT] = {
    "Golden", "Sakura", "Ocean", "Aurora", "Obsidian"
};

static uint32_t theme_accent(void) {
    static const uint32_t acc[WALL_THEME_COUNT] = {
        0xFFF48C58u, /* Golden Gate International Orange-Gold */
        0xFFF9A8C9u, /* Twilight Sakura */
        0xFF6AB8FFu, /* Midnight Ocean */
        0xFF6CE0C0u, /* Aurora Mint */
        0xFFEA72A2u  /* Obsidian Rose */
    };
    int th = (wall_theme >= 0 && wall_theme < WALL_THEME_COUNT) ? wall_theme : 0;
    return acc[th];
}

static void set_wallpaper_theme(int theme_idx) {
    if (theme_idx < 0 || theme_idx >= WALL_THEME_COUNT) theme_idx = 0;
    wall_theme = theme_idx;
    render_wallpaper();
    char msg[80];
    snprintf(msg, sizeof(msg), "Theme: %s", wall_theme_names[wall_theme]);
    show_toast(msg);
}

/* ─── 1. Activity Monitor (/proc Live Process Table) ──────────────────────── */
#define MAX_PROCS 96
typedef struct {
    int pid;
    char name[32];
    char state;
    unsigned long rss_kb;
} ProcEntry;

static ProcEntry proc_list[MAX_PROCS];
static int proc_count = 0;
static int proc_scroll = 0;
static int proc_selected = -1;
static unsigned long long prev_cpu_total = 0, prev_cpu_idle = 0;
static int cpu_usage_pct = 0;

static int cmp_proc_rss(const void *a, const void *b) {
    const ProcEntry *pa = (const ProcEntry *)a;
    const ProcEntry *pb = (const ProcEntry *)b;
    if (pb->rss_kb != pa->rss_kb) return (pb->rss_kb > pa->rss_kb) ? 1 : -1;
    return pa->pid - pb->pid;
}

static void refresh_activity_monitor(void) {
    /* CPU usage delta from /proc/stat */
    FILE *sf = fopen("/proc/stat", "r");
    if (sf) {
        unsigned long long u=0, n=0, s=0, id=0, io=0, irq=0, sirq=0, st=0;
        if (fscanf(sf, "cpu %llu %llu %llu %llu %llu %llu %llu %llu",
                   &u, &n, &s, &id, &io, &irq, &sirq, &st) >= 4) {
            unsigned long long total = u + n + s + id + io + irq + sirq + st;
            unsigned long long idle = id + io;
            if (prev_cpu_total > 0 && total > prev_cpu_total) {
                unsigned long long dt = total - prev_cpu_total;
                unsigned long long di = idle - prev_cpu_idle;
                cpu_usage_pct = (int)(((dt - di) * 100ULL) / dt);
                if (cpu_usage_pct < 0) cpu_usage_pct = 0;
                if (cpu_usage_pct > 100) cpu_usage_pct = 100;
            }
            prev_cpu_total = total;
            prev_cpu_idle = idle;
        }
        fclose(sf);
    }

    proc_count = 0;
    DIR *d = opendir("/proc");
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && proc_count < MAX_PROCS) {
        if (!isdigit((unsigned char)ent->d_name[0])) continue;
        int pid = atoi(ent->d_name);
        if (pid <= 0) continue;

        ProcEntry pe;
        memset(&pe, 0, sizeof(pe));
        pe.pid = pid;
        pe.state = 'S';
        snprintf(pe.name, sizeof(pe.name), "proc-%d", pid);

        char path[96];
        snprintf(path, sizeof(path), "/proc/%d/comm", pid);
        FILE *cf = fopen(path, "r");
        if (cf) {
            if (fgets(pe.name, sizeof(pe.name), cf)) {
                char *nl = strpbrk(pe.name, "\r\n");
                if (nl) *nl = '\0';
            }
            fclose(cf);
        }

        snprintf(path, sizeof(path), "/proc/%d/status", pid);
        FILE *stf = fopen(path, "r");
        if (stf) {
            char line[128];
            while (fgets(line, sizeof(line), stf)) {
                if (strncmp(line, "State:", 6) == 0) {
                    char *p = line + 6;
                    while (*p == ' ' || *p == '\t') p++;
                    if (*p) pe.state = *p;
                } else if (strncmp(line, "VmRSS:", 6) == 0) {
                    if (sscanf(line + 6, "%lu", &pe.rss_kb) != 1) pe.rss_kb = 0;
                }
            }
            fclose(stf);
        }
        proc_list[proc_count++] = pe;
    }
    closedir(d);
    if (proc_count > 1) qsort(proc_list, (size_t)proc_count, sizeof(ProcEntry), cmp_proc_rss);
    if (proc_scroll >= proc_count) proc_scroll = 0;
    if (proc_selected >= proc_count) proc_selected = -1;
}

static void draw_monitor_body(Window *w) {
    int bx = w->x + 1, by = w->y + TITLEBAR_H, bw = w->w - 2, bh = w->h - TITLEBAR_H - 1;
    set_clip(bx, by, bw, bh);

    /* Top summary metrics: CPU + RAM gauges */
    int card_w = (bw - 36) / 2;
    fill_rounded_rect(bx + 12, by + 10, card_w, 58, 8, 0xCC14101Eu);
    stroke_rounded_rect(bx + 12, by + 10, card_w, 58, 8, COL_BORDER);
    char cbuf[96];
    snprintf(cbuf, sizeof(cbuf), "CPU Load: %d%%", cpu_usage_pct);
    draw_text(bx + 22, by + 18, cbuf, COL_SAKURA);
    fill_rounded_rect(bx + 22, by + 44, card_w - 20, 10, 5, COL_PANEL_BG);
    int cw = ((card_w - 20) * cpu_usage_pct) / 100;
    if (cw < 6 && cpu_usage_pct > 0) cw = 6;
    fill_rounded_rect(bx + 22, by + 44, cw, 10, 5, COL_SAKURA);

    int rx = bx + 24 + card_w;
    fill_rounded_rect(rx, by + 10, card_w, 58, 8, 0xCC14101Eu);
    stroke_rounded_rect(rx, by + 10, card_w, 58, 8, COL_BORDER);
    unsigned long used_kb = sys_stats.mem_total_kb > sys_stats.mem_avail_kb ?
                            (sys_stats.mem_total_kb - sys_stats.mem_avail_kb) : 0;
    int mpct = sys_stats.mem_total_kb > 0 ? (int)((used_kb * 100) / sys_stats.mem_total_kb) : 0;
    snprintf(cbuf, sizeof(cbuf), "Memory: %luM / %luM (%d%%)",
             used_kb / 1024, sys_stats.mem_total_kb / 1024, mpct);
    draw_text(rx + 10, by + 18, cbuf, COL_MINT);
    fill_rounded_rect(rx + 10, by + 44, card_w - 20, 10, 5, COL_PANEL_BG);
    int mw = ((card_w - 20) * mpct) / 100;
    if (mw < 6 && mpct > 0) mw = 6;
    fill_rounded_rect(rx + 10, by + 44, mw, 10, 5, COL_MINT);

    /* Action toolbar */
    int ty = by + 76;
    char pcnt[64];
    snprintf(pcnt, sizeof(pcnt), "Processes (%d active)", proc_count);
    draw_text(bx + 14, ty + 4, pcnt, COL_TEXT_MID);

    fill_rounded_rect(bx + bw - 186, ty, 80, 24, 6, COL_PANEL_BG);
    stroke_rounded_rect(bx + bw - 186, ty, 80, 24, 6, COL_BORDER);
    draw_text(bx + bw - 186 + (80 - ui_text_width("Refresh")) / 2, ty + 4, "Refresh", COL_TEXT_HI);

    fill_rounded_rect(bx + bw - 98, ty, 86, 24, 6, 0xCC5A2438u);
    stroke_rounded_rect(bx + bw - 98, ty, 86, 24, 6, COL_TRAFFIC_RED);
    draw_text(bx + bw - 98 + (86 - ui_text_width("End Proc")) / 2, ty + 4, "End Proc", COL_TEXT_HI);

    /* Process table */
    int tbl_x = bx + 12, tbl_y = by + 108, tbl_w = bw - 24, tbl_h = bh - 120;
    fill_rounded_rect(tbl_x, tbl_y, tbl_w, tbl_h, 8, 0xCC130F1Cu);
    stroke_rounded_rect(tbl_x, tbl_y, tbl_w, tbl_h, 8, 0x38FFFFFFu);

    fill_rect(tbl_x + 1, tbl_y + 1, tbl_w - 2, 22, 0xAA251D34u);
    draw_text(tbl_x + 12, tbl_y + 3, "PID", COL_SAKURA);
    draw_text(tbl_x + 76, tbl_y + 3, "Process Name", COL_SAKURA);
    draw_text(tbl_x + tbl_w - 150, tbl_y + 3, "State", COL_SAKURA);
    draw_text(tbl_x + tbl_w - 86, tbl_y + 3, "Memory", COL_SAKURA);

    set_clip(tbl_x + 4, tbl_y + 24, tbl_w - 8, tbl_h - 28);
    int row_h = 22;
    int max_vis = (tbl_h - 28) / row_h;
    for (int i = 0; i < max_vis && (proc_scroll + i) < proc_count; i++) {
        int idx = proc_scroll + i;
        ProcEntry *p = &proc_list[idx];
        int ry = tbl_y + 26 + i * row_h;
        if (idx == proc_selected) {
            fill_rounded_rect(tbl_x + 4, ry, tbl_w - 8, row_h - 2, 4, 0x55F9A8C9u);
        }
        char pid_s[16], st_s[8], mem_s[32];
        snprintf(pid_s, sizeof(pid_s), "%d", p->pid);
        snprintf(st_s, sizeof(st_s), "%c", p->state);
        if (p->rss_kb >= 1024) snprintf(mem_s, sizeof(mem_s), "%.1fM", (double)p->rss_kb / 1024.0);
        else snprintf(mem_s, sizeof(mem_s), "%luK", p->rss_kb);
        draw_text(tbl_x + 12, ry + 3, pid_s, COL_TEXT_DIM);
        draw_text(tbl_x + 76, ry + 3, p->name, COL_TEXT_HI);
        draw_text(tbl_x + tbl_w - 144, ry + 3, st_s, (p->state == 'R') ? COL_MINT : COL_TEXT_MID);
        draw_text(tbl_x + tbl_w - 86, ry + 3, mem_s, COL_CREAM);
    }
    reset_clip();
}

static void handle_monitor_click(Window *w, int x, int y) {
    int bx = w->x + 1, by = w->y + TITLEBAR_H, bw = w->w - 2, bh = w->h - TITLEBAR_H - 1;
    int ty = by + 76;
    if (y >= ty && y < ty + 24) {
        if (x >= bx + bw - 186 && x < bx + bw - 106) {
            refresh_activity_monitor();
            mark_dirty_rect(w->x, w->y, w->x + w->w, w->y + w->h);
            return;
        }
        if (x >= bx + bw - 98 && x < bx + bw - 12 && proc_selected >= 0 && proc_selected < proc_count) {
            int target_pid = proc_list[proc_selected].pid;
            if (target_pid <= 1 || target_pid == (int)getpid()) {
                show_toast("Protected system process");
            } else if (kill(target_pid, SIGTERM) == 0) {
                char msg[64];
                snprintf(msg, sizeof(msg), "Sent SIGTERM to PID %d", target_pid);
                show_toast(msg);
                refresh_activity_monitor();
            } else {
                show_toast("Failed to end process");
            }
            return;
        }
    }
    int tbl_x = bx + 12, tbl_y = by + 108, tbl_w = bw - 24, tbl_h = bh - 120;
    if (x >= tbl_x && x < tbl_x + tbl_w && y >= tbl_y + 26 && y < tbl_y + tbl_h) {
        int row = (y - (tbl_y + 26)) / 22;
        if (proc_scroll + row < proc_count) {
            proc_selected = proc_scroll + row;
            mark_dirty_rect(w->x, w->y, w->x + w->w, w->y + w->h);
        }
    }
}

/* ─── 2. System Settings (macOS Two-Pane Settings App) ────────────────────── */
static int settings_tab = 0; /* 0=Appearance, 1=Fonts, 2=Wallpaper, 3=Display & About */
static const char *settings_tabs[4] = { "Appearance", "Fonts", "Wallpaper", "System" };

static void draw_settings_body(Window *w) {
    int bx = w->x + 1, by = w->y + TITLEBAR_H, bw = w->w - 2, bh = w->h - TITLEBAR_H - 1;
    set_clip(bx, by, bw, bh);

    /* Left sidebar */
    int sb_w = 148;
    fill_rounded_rect(bx + 8, by + 8, sb_w, bh - 16, 8, 0xBB130F1Cu);
    stroke_rounded_rect(bx + 8, by + 8, sb_w, bh - 16, 8, 0x30FFFFFFu);
    draw_text(bx + 20, by + 18, "Settings", COL_TEXT_DIM);

    for (int i = 0; i < 4; i++) {
        int iy = by + 46 + i * 34;
        bool sel = (settings_tab == i);
        if (sel) fill_rounded_rect(bx + 14, iy, sb_w - 12, 28, 6, 0x66F9A8C9u);
        draw_text(bx + 24, iy + 6, settings_tabs[i], sel ? COL_TEXT_HI : COL_TEXT_MID);
    }

    /* Right detail pane */
    int px = bx + sb_w + 18, py = by + 12, pw = bw - sb_w - 28, ph = bh - 24;
    fill_rounded_rect(px, py, pw, ph, 8, 0xBB14101Eu);
    stroke_rounded_rect(px, py, pw, ph, 8, 0x30FFFFFFu);
    set_clip(px + 12, py + 10, pw - 24, ph - 20);

    if (settings_tab == 0) {
        draw_text(px + 16, py + 16, "Appearance & GLSL Liquid Glass", COL_SAKURA);
        draw_text(px + 16, py + 42, "Choose active glass compositor shader preset:", COL_TEXT_MID);
        int gw = (pw - 44) / 3;
        for (int i = 0; i < 3; i++) {
            int gx = px + 16 + i * (gw + 6);
            bool sel = (glass_u.mode == i);
            fill_rounded_rect(gx, py + 70, gw, 32, 7, sel ? COL_MINT : COL_PANEL_BG);
            if (!sel) stroke_rounded_rect(gx, py + 70, gw, 32, 7, COL_BORDER);
            draw_text(gx + (gw - ui_text_width(glass_mode_pills[i])) / 2, py + 78,
                      glass_mode_pills[i], sel ? 0xFF171321u : COL_TEXT_HI);
        }
        char uinfo[256];
        snprintf(uinfo, sizeof(uinfo), "Bevel: %.1fpx   Refract: %.1fpx   Dispersion: %.1fpx",
                 glass_u.bevel_px, glass_u.refract_strength, glass_u.dispersion);
        draw_text(px + 16, py + 118, uinfo, COL_TEXT_DIM);

        draw_text(px + 16, py + 154, "Display Brightness", COL_TEXT_HI);
        int br_pct = (int)(display_brightness * 100.0f + 0.5f);
        snprintf(uinfo, sizeof(uinfo), "%d%%", br_pct);
        draw_text(px + pw - 58, py + 154, uinfo, COL_SAKURA);
        int sl_w = pw - 36;
        fill_rounded_rect(px + 16, py + 180, sl_w, 12, 6, COL_PANEL_BG);
        int fw = (int)((float)sl_w * ((display_brightness - 0.55f) / 0.45f));
        if (fw < 10) fw = 10;
        if (fw > sl_w) fw = sl_w;
        fill_rounded_rect(px + 16, py + 180, fw, 12, 6, COL_SAKURA);

        draw_text(px + 16, py + 218, "GLSL Shaders: /System/Library/Shaders/", COL_MINT);
    } else if (settings_tab == 1) {
        draw_text(px + 16, py + 16, "System Typography (TrueType)", COL_SAKURA);
        draw_text(px + 16, py + 42, "Active UI Font:", COL_TEXT_DIM);
        draw_text(px + 130, py + 42, active_font_name(), COL_MINT);
        for (int i = 0; i < UI_FONT_COUNT; i++) {
            int ry = py + 76 + i * 38;
            bool sel = (active_font == i);
            fill_rounded_rect(px + 16, ry, pw - 32, 30, 7, sel ? COL_SAKURA : COL_PANEL_BG);
            if (!sel) stroke_rounded_rect(px + 16, ry, pw - 32, 30, 7, COL_BORDER);
            draw_text(px + 28, ry + 7, ui_fonts[i].label, sel ? 0xFF171321u : COL_TEXT_HI);
        }
        draw_text(px + 16, py + 236, "Drop licensed SF-Pro.ttf in /System/Library/Fonts/Custom/", COL_TEXT_DIM);
    } else if (settings_tab == 2) {
        draw_text(px + 16, py + 16, "Desktop Wallpaper & Theme Edition", theme_accent());
        draw_text(px + 16, py + 42, "Procedural GLSL-parity themes (re-blurs live):", COL_TEXT_MID);
        static const uint32_t theme_swatches[WALL_THEME_COUNT] = {
            0xFFE0533Cu, 0xFF9E4A76u, 0xFF285C8Fu, 0xFF2B7A6Eu, 0xFF6B2D5Cu
        };
        for (int i = 0; i < WALL_THEME_COUNT; i++) {
            int ry = py + 72 + i * 36;
            bool sel = (wall_theme == i);
            fill_rounded_rect(px + 16, ry, pw - 32, 30, 7, sel ? 0x55F48C58u : COL_PANEL_BG);
            stroke_rounded_rect(px + 16, ry, pw - 32, 30, 7, sel ? theme_accent() : COL_BORDER);
            draw_circle(px + 34, ry + 15, 8, theme_swatches[i]);
            draw_text(px + 52, ry + 7, wall_theme_names[i], COL_TEXT_HI);
            if (i == 0) draw_text(px + pw - 118, ry + 7, "Edition", COL_CREAM);
        }
    } else {
        draw_text(px + 16, py + 16, "MochiOS Golden Gate — System Info", theme_accent());
        char line[160];
        draw_text(px + 16, py + 48, "OS:", COL_TEXT_DIM);
        draw_text(px + 106, py + 48, sys_stats.os_pretty, COL_TEXT_HI);
        draw_text(px + 16, py + 74, "Edition:", COL_TEXT_DIM);
        draw_text(px + 106, py + 74, "Golden Gate (macOS Full Icon Suite)", theme_accent());
        draw_text(px + 16, py + 100, "Kernel:", COL_TEXT_DIM);
        draw_text(px + 106, py + 100, sys_stats.kernel_rel, COL_TEXT_HI);
        draw_text(px + 16, py + 126, "CPU:", COL_TEXT_DIM);
        draw_text(px + 106, py + 126, sys_stats.cpu_model, COL_TEXT_HI);
        snprintf(line, sizeof(line), "%dx%d @ %dbpp (%.16s)", fb_w, fb_h, (int)vinfo.bits_per_pixel, finfo.id);
        draw_text(px + 16, py + 152, "Display:", COL_TEXT_DIM);
        draw_text(px + 106, py + 152, line, COL_CREAM);
        snprintf(line, sizeof(line), "%d firmware blobs (/lib/firmware)", sys_stats.fw_files);
        draw_text(px + 16, py + 178, "Firmware:", COL_TEXT_DIM);
        draw_text(px + 106, py + 178, line, COL_LAVENDER);
        snprintf(line, sizeof(line), "/Applications (%d built-in + %d custom .app)", APP_COUNT, custom_app_count);
        draw_text(px + 16, py + 204, "Apps:", COL_TEXT_DIM);
        draw_text(px + 106, py + 204, line, COL_MINT);
        draw_text(px + 16, py + 230, "CLI Starter:", COL_TEXT_DIM);
        draw_text(px + 106, py + 230, "/usr/bin/open -a <App>  (/run/mochi-desktop.ctl)", theme_accent());
    }
    reset_clip();
}

static void handle_settings_click(Window *w, int x, int y) {
    int bx = w->x + 1, by = w->y + TITLEBAR_H, bw = w->w - 2;
    int sb_w = 148;
    if (x >= bx + 14 && x < bx + sb_w + 2) {
        for (int i = 0; i < 4; i++) {
            int iy = by + 46 + i * 34;
            if (y >= iy && y < iy + 28) {
                settings_tab = i;
                mark_dirty_rect(w->x, w->y, w->x + w->w, w->y + w->h);
                return;
            }
        }
    }
    int px = bx + sb_w + 18, py = by + 12, pw = bw - sb_w - 28;
    if (settings_tab == 0) {
        int gw = (pw - 44) / 3;
        if (y >= py + 70 && y < py + 102) {
            for (int i = 0; i < 3; i++) {
                int gx = px + 16 + i * (gw + 6);
                if (x >= gx && x < gx + gw) { apply_glass_preset(i); return; }
            }
        }
        int sl_w = pw - 36;
        if (y >= py + 174 && y < py + 198 && x >= px + 16 && x <= px + 16 + sl_w) {
            float t = (float)(x - (px + 16)) / (float)sl_w;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            display_brightness = 0.55f + t * 0.45f;
            render_wallpaper();
            mark_dirty_full();
            return;
        }
    } else if (settings_tab == 1) {
        for (int i = 0; i < UI_FONT_COUNT; i++) {
            int ry = py + 76 + i * 38;
            if (x >= px + 16 && x < px + pw - 16 && y >= ry && y < ry + 30) {
                select_ui_font(i);
                char msg[64];
                snprintf(msg, sizeof(msg), "Font: %s", ui_fonts[i].label);
                show_toast(msg);
                return;
            }
        }
    } else if (settings_tab == 2) {
        for (int i = 0; i < WALL_THEME_COUNT; i++) {
            int ry = py + 72 + i * 36;
            if (x >= px + 16 && x < px + pw - 16 && y >= ry && y < ry + 30) {
                set_wallpaper_theme(i);
                return;
            }
        }
    }
}

/* ─── 3. Clock, Analog Face, Stopwatch & Countdown Timer ──────────────────── */
static bool sw_running = false;
static double sw_elapsed = 0.0;
static time_t sw_last_tick = 0;
static int timer_rem_sec = 0;
static bool timer_running = false;

static void draw_line_bresenham(int x0, int y0, int x1, int y1, uint32_t col) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        put_px(x0, y0, col);
        put_px(x0 + 1, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void tick_clock_app(time_t now) {
    if (sw_last_tick == 0) sw_last_tick = now;
    double dt = difftime(now, sw_last_tick);
    sw_last_tick = now;
    if (dt > 0.0 && dt < 5.0) {
        if (sw_running) sw_elapsed += dt;
        if (timer_running && timer_rem_sec > 0) {
            timer_rem_sec -= (int)dt;
            if (timer_rem_sec <= 0) {
                timer_rem_sec = 0;
                timer_running = false;
                show_toast("Timer finished!");
            }
        }
    }
}

static void draw_clock_body(Window *w) {
    int bx = w->x + 1, by = w->y + TITLEBAR_H, bw = w->w - 2, bh = w->h - TITLEBAR_H - 1;
    set_clip(bx, by, bw, bh);

    time_t now = time(NULL);
    struct tm *tm_now = localtime(&now);
    int hr = tm_now ? tm_now->tm_hour : 0;
    int mn = tm_now ? tm_now->tm_min  : 0;
    int sc = tm_now ? tm_now->tm_sec  : 0;

    /* Analog clock face (left side) */
    int cx = bx + 92, cy = by + 98, cr = 68;
    draw_circle(cx, cy, cr, 0xCC14101Eu);
    for (int i = 0; i < 12; i++) {
        float ang = (float)i * (3.14159265f / 6.0f) - 1.5707963f;
        int tx = cx + (int)(cosf(ang) * (float)(cr - 9));
        int ty = cy + (int)(sinf(ang) * (float)(cr - 9));
        draw_circle(tx, ty, (i % 3 == 0) ? 2 : 1, (i % 3 == 0) ? COL_SAKURA : COL_TEXT_DIM);
    }
    float ah = ((float)(hr % 12) + (float)mn / 60.0f) * (3.14159265f / 6.0f) - 1.5707963f;
    float am = ((float)mn + (float)sc / 60.0f) * (3.14159265f / 30.0f) - 1.5707963f;
    float as = (float)sc * (3.14159265f / 30.0f) - 1.5707963f;
    draw_line_bresenham(cx, cy, cx + (int)(cosf(ah) * 36.0f), cy + (int)(sinf(ah) * 36.0f), COL_TEXT_HI);
    draw_line_bresenham(cx, cy, cx + (int)(cosf(am) * 50.0f), cy + (int)(sinf(am) * 50.0f), COL_LAVENDER);
    draw_line_bresenham(cx, cy, cx + (int)(cosf(as) * 56.0f), cy + (int)(sinf(as) * 56.0f), COL_SAKURA);
    draw_circle(cx, cy, 4, COL_SAKURA);

    /* Right side: Digital clock + date */
    char tstr[64], dstr[64];
    if (tm_now) {
        strftime(tstr, sizeof(tstr), "%H:%M:%S", tm_now);
        strftime(dstr, sizeof(dstr), "%a, %b %d %Y", tm_now);
    } else {
        snprintf(tstr, sizeof(tstr), "--:--:--");
        snprintf(dstr, sizeof(dstr), "MochiOS Clock");
    }
    draw_text_s(bx + 184, by + 48, tstr, COL_TEXT_HI, 2);
    draw_text(bx + 184, by + 90, dstr, COL_SAKURA);
    draw_text(bx + 184, by + 114, "UTC System Clock", COL_TEXT_DIM);

    /* Stopwatch section */
    int sy = by + 186;
    fill_rounded_rect(bx + 14, sy, bw - 28, 62, 8, 0xCC14101Eu);
    stroke_rounded_rect(bx + 14, sy, bw - 28, 62, 8, COL_BORDER);
    int sw_s = (int)sw_elapsed;
    char swbuf[64];
    snprintf(swbuf, sizeof(swbuf), "Stopwatch: %02d:%02d", sw_s / 60, sw_s % 60);
    draw_text(bx + 26, sy + 10, swbuf, COL_MINT);

    fill_rounded_rect(bx + 26, sy + 32, 76, 22, 5, sw_running ? 0xFFE38BB2u : COL_MINT);
    const char *sw_lbl = sw_running ? "Pause" : "Start";
    draw_text(bx + 26 + (76 - ui_text_width(sw_lbl)) / 2, sy + 35, sw_lbl, 0xFF171321u);

    fill_rounded_rect(bx + 110, sy + 32, 70, 22, 5, COL_PANEL_BG);
    stroke_rounded_rect(bx + 110, sy + 32, 70, 22, 5, COL_BORDER);
    draw_text(bx + 110 + (70 - ui_text_width("Reset")) / 2, sy + 35, "Reset", COL_TEXT_HI);

    /* Timer section */
    int ty = by + 258;
    fill_rounded_rect(bx + 14, ty, bw - 28, 64, 8, 0xCC14101Eu);
    stroke_rounded_rect(bx + 14, ty, bw - 28, 64, 8, COL_BORDER);
    snprintf(swbuf, sizeof(swbuf), "Timer: %02d:%02d %s",
             timer_rem_sec / 60, timer_rem_sec % 60, timer_running ? "(running)" : "");
    draw_text(bx + 26, ty + 10, swbuf, COL_CREAM);

    const char *tbtns[4] = { "+1m", "+5m", timer_running ? "Stop" : "Go", "Clear" };
    for (int i = 0; i < 4; i++) {
        int tx = bx + 26 + i * 74;
        fill_rounded_rect(tx, ty + 34, 66, 22, 5, (i == 2) ? COL_SAKURA : COL_PANEL_BG);
        if (i != 2) stroke_rounded_rect(tx, ty + 34, 66, 22, 5, COL_BORDER);
        draw_text(tx + (66 - ui_text_width(tbtns[i])) / 2, ty + 37,
                  tbtns[i], (i == 2) ? 0xFF171321u : COL_TEXT_HI);
    }
    reset_clip();
}

static void handle_clock_click(Window *w, int x, int y) {
    int bx = w->x + 1, by = w->y + TITLEBAR_H;
    int sy = by + 186;
    if (y >= sy + 32 && y < sy + 54) {
        if (x >= bx + 26 && x < bx + 102) { sw_running = !sw_running; sw_last_tick = time(NULL); }
        else if (x >= bx + 110 && x < bx + 180) { sw_running = false; sw_elapsed = 0.0; }
        mark_dirty_rect(w->x, w->y, w->x + w->w, w->y + w->h);
        return;
    }
    int ty = by + 258;
    if (y >= ty + 34 && y < ty + 56) {
        for (int i = 0; i < 4; i++) {
            int tx = bx + 26 + i * 74;
            if (x >= tx && x < tx + 66) {
                if (i == 0) timer_rem_sec += 60;
                else if (i == 1) timer_rem_sec += 300;
                else if (i == 2) { if (timer_rem_sec > 0) timer_running = !timer_running; sw_last_tick = time(NULL); }
                else { timer_running = false; timer_rem_sec = 0; }
                mark_dirty_rect(w->x, w->y, w->x + w->w, w->y + w->h);
                return;
            }
        }
    }
}

/* ─── 4. Calendar (Live Monthly Calendar) ─────────────────────────────────── */
static int cal_year = 2026;
static int cal_month = 11; /* 0..11 */
static bool cal_inited = false;

static void cal_init_today(void) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    if (t) {
        cal_year = t->tm_year + 1900;
        cal_month = t->tm_mon;
    }
    cal_inited = true;
}

static int days_in_month(int y, int m) {
    static const int dm[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    if (m == 1 && ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0))) return 29;
    return dm[m];
}

static void draw_calendar_body(Window *w) {
    if (!cal_inited) cal_init_today();
    int bx = w->x + 1, by = w->y + TITLEBAR_H, bw = w->w - 2, bh = w->h - TITLEBAR_H - 1;
    set_clip(bx, by, bw, bh);

    static const char *mnames[12] = {
        "January","February","March","April","May","June",
        "July","August","September","October","November","December"
    };
    static const char *wdays[7] = { "Su","Mo","Tu","We","Th","Fr","Sa" };

    /* Header bar */
    char hdr[64];
    snprintf(hdr, sizeof(hdr), "%s %d", mnames[cal_month], cal_year);
    draw_text(bx + 18, by + 16, hdr, COL_TEXT_HI);

    const char *nav[3] = { "<", "Today", ">" };
    int nx[3] = { bx + bw - 134, bx + bw - 98, bx + bw - 40 };
    int nw[3] = { 30, 52, 30 };
    for (int i = 0; i < 3; i++) {
        fill_rounded_rect(nx[i], by + 12, nw[i], 24, 5, COL_PANEL_BG);
        stroke_rounded_rect(nx[i], by + 12, nw[i], 24, 5, COL_BORDER);
        draw_text(nx[i] + (nw[i] - ui_text_width(nav[i])) / 2, by + 16, nav[i], COL_TEXT_HI);
    }

    int cw = (bw - 28) / 7;
    for (int d = 0; d < 7; d++) {
        int dx = bx + 14 + d * cw;
        draw_text(dx + (cw - ui_text_width(wdays[d])) / 2, by + 48, wdays[d],
                  (d == 0 || d == 6) ? COL_SAKURA : COL_TEXT_DIM);
    }
    fill_rect(bx + 14, by + 70, bw - 28, 1, COL_BORDER);

    struct tm first = {0};
    first.tm_year = cal_year - 1900;
    first.tm_mon = cal_month;
    first.tm_mday = 1;
    mktime(&first);
    int start_wd = first.tm_wday;
    int ndays = days_in_month(cal_year, cal_month);

    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    int tod_y = t ? t->tm_year + 1900 : -1;
    int tod_m = t ? t->tm_mon : -1;
    int tod_d = t ? t->tm_mday : -1;

    int row_h = (bh - 86) / 6;
    if (row_h < 28) row_h = 28;
    for (int day = 1; day <= ndays; day++) {
        int slot = start_wd + (day - 1);
        int col = slot % 7;
        int row = slot / 7;
        int dx = bx + 14 + col * cw;
        int dy = by + 78 + row * row_h;
        bool is_today = (cal_year == tod_y && cal_month == tod_m && day == tod_d);
        if (is_today) {
            fill_rounded_rect(dx + 4, dy, cw - 8, row_h - 4, 7, COL_SAKURA);
        }
        char ds[16];
        snprintf(ds, sizeof(ds), "%d", day);
        draw_text(dx + (cw - ui_text_width(ds)) / 2, dy + (row_h - FONT_H) / 2 - 2, ds,
                  is_today ? 0xFF171321u : ((col == 0 || col == 6) ? COL_LAVENDER : COL_TEXT_HI));
    }
    reset_clip();
}

static void handle_calendar_click(Window *w, int x, int y) {
    int bx = w->x + 1, by = w->y + TITLEBAR_H, bw = w->w - 2;
    if (y >= by + 12 && y < by + 36) {
        if (x >= bx + bw - 134 && x < bx + bw - 104) {
            cal_month--;
            if (cal_month < 0) { cal_month = 11; cal_year--; }
        } else if (x >= bx + bw - 98 && x < bx + bw - 46) {
            cal_init_today();
        } else if (x >= bx + bw - 40 && x < bx + bw - 10) {
            cal_month++;
            if (cal_month > 11) { cal_month = 0; cal_year++; }
        }
        mark_dirty_rect(w->x, w->y, w->x + w->w, w->y + w->h);
    }
}

/* ─── 5. Sketch / Paint Interactive Canvas ────────────────────────────────── */
#define SKETCH_W 480
#define SKETCH_H 300
static uint32_t sketch_buf[SKETCH_W * SKETCH_H];
static bool sketch_inited = false;
static uint32_t sketch_color = COL_SAKURA;
static int sketch_brush = 3;
static bool sketch_drawing = false;
static int sketch_prev_x = -1, sketch_prev_y = -1;

static const uint32_t sketch_palette[6] = {
    COL_SAKURA, COL_MINT, COL_LAVENDER, COL_CREAM, 0xFFFFFFFFu, 0xFF14101Eu
};

static void sketch_clear(void) {
    for (int i = 0; i < SKETCH_W * SKETCH_H; i++) sketch_buf[i] = 0xFF14101Eu;
    sketch_inited = true;
}

static void sketch_dab(int cx, int cy) {
    int r = sketch_brush;
    int r2 = r * r;
    for (int dy = -r; dy <= r; dy++) {
        int py = cy + dy;
        if (py < 0 || py >= SKETCH_H) continue;
        for (int dx = -r; dx <= r; dx++) {
            int px = cx + dx;
            if (px < 0 || px >= SKETCH_W) continue;
            if (dx * dx + dy * dy <= r2) sketch_buf[py * SKETCH_W + px] = sketch_color;
        }
    }
}

static void sketch_stroke_to(int x1, int y1) {
    if (sketch_prev_x < 0) { sketch_dab(x1, y1); sketch_prev_x = x1; sketch_prev_y = y1; return; }
    int x0 = sketch_prev_x, y0 = sketch_prev_y;
    int steps = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
    if (steps < 1) steps = 1;
    for (int i = 0; i <= steps; i++) {
        int px = x0 + ((x1 - x0) * i) / steps;
        int py = y0 + ((y1 - y0) * i) / steps;
        sketch_dab(px, py);
    }
    sketch_prev_x = x1;
    sketch_prev_y = y1;
}

static void sketch_save_ppm(void) {
    FILE *f = fopen("/tmp/mochi-sketch.ppm", "wb");
    if (!f) {
        show_toast("Failed to save sketch");
        return;
    }
    fprintf(f, "P6\n%d %d\n255\n", SKETCH_W, SKETCH_H);
    uint8_t row[SKETCH_W * 3];
    for (int y = 0; y < SKETCH_H; y++) {
        for (int x = 0; x < SKETCH_W; x++) {
            uint32_t c = sketch_buf[y * SKETCH_W + x];
            row[x * 3 + 0] = (uint8_t)((c >> 16) & 0xFFu);
            row[x * 3 + 1] = (uint8_t)((c >> 8) & 0xFFu);
            row[x * 3 + 2] = (uint8_t)(c & 0xFFu);
        }
        if (fwrite(row, 1, sizeof(row), f) != sizeof(row)) break;
    }
    fclose(f);
    show_toast("Saved /tmp/mochi-sketch.ppm");
}

static void draw_sketch_body(Window *w) {
    if (!sketch_inited) sketch_clear();
    int bx = w->x + 1, by = w->y + TITLEBAR_H, bw = w->w - 2, bh = w->h - TITLEBAR_H - 1;
    set_clip(bx, by, bw, bh);

    /* Toolbar */
    fill_rounded_rect(bx + 10, by + 8, bw - 20, 32, 6, 0xCC1C1528u);
    for (int i = 0; i < 6; i++) {
        int cx = bx + 26 + i * 28;
        int cy = by + 24;
        if (sketch_color == sketch_palette[i]) draw_circle(cx, cy, 10, 0xFFFFFFFFu);
        draw_circle(cx, cy, 8, sketch_palette[i]);
    }
    const char *sizes[3] = { "S", "M", "L" };
    int bvals[3] = { 2, 4, 8 };
    for (int i = 0; i < 3; i++) {
        int sx = bx + 206 + i * 32;
        bool sel = (sketch_brush == bvals[i]);
        fill_rounded_rect(sx, by + 13, 26, 22, 5, sel ? COL_SAKURA : COL_PANEL_BG);
        draw_text(sx + (26 - ui_text_width(sizes[i])) / 2, by + 16, sizes[i], sel ? 0xFF171321u : COL_TEXT_HI);
    }
    fill_rounded_rect(bx + bw - 138, by + 13, 56, 22, 5, COL_MINT);
    draw_text(bx + bw - 138 + (56 - ui_text_width("Save")) / 2, by + 16, "Save", 0xFF171321u);

    fill_rounded_rect(bx + bw - 74, by + 13, 56, 22, 5, COL_PANEL_BG);
    stroke_rounded_rect(bx + bw - 74, by + 13, 56, 22, 5, COL_BORDER);
    draw_text(bx + bw - 74 + (56 - ui_text_width("Clear")) / 2, by + 16, "Clear", COL_TEXT_HI);

    /* Canvas blit */
    int cv_x = bx + 10, cv_y = by + 46;
    int cw = bw - 20; if (cw > SKETCH_W) cw = SKETCH_W;
    int ch = bh - 56; if (ch > SKETCH_H) ch = SKETCH_H;
    for (int y = 0; y < ch; y++) {
        int py = cv_y + y;
        if (py < clip_y0 || py >= clip_y1) continue;
        int x0 = cv_x < clip_x0 ? clip_x0 : cv_x;
        int x1 = (cv_x + cw) > clip_x1 ? clip_x1 : (cv_x + cw);
        if (x0 >= x1) continue;
        memcpy(&backbuf[py * fb_w + x0], &sketch_buf[y * SKETCH_W + (x0 - cv_x)],
               (size_t)(x1 - x0) * sizeof(uint32_t));
    }
    stroke_rounded_rect(cv_x, cv_y, cw, ch, 4, COL_BORDER);
    reset_clip();
}

static void handle_sketch_drag(Window *w, int x, int y) {
    if (!sketch_drawing || !sketch_inited) return;
    int bx = w->x + 1, by = w->y + TITLEBAR_H, bw = w->w - 2, bh = w->h - TITLEBAR_H - 1;
    int cv_x = bx + 10, cv_y = by + 46;
    int cw = bw - 20; if (cw > SKETCH_W) cw = SKETCH_W;
    int ch = bh - 56; if (ch > SKETCH_H) ch = SKETCH_H;
    if (cw <= 0 || ch <= 0) return;
    int lx = clamp_i(x - cv_x, 0, cw - 1);
    int ly = clamp_i(y - cv_y, 0, ch - 1);
    sketch_stroke_to(lx, ly);
    mark_dirty_rect(cv_x, cv_y, cv_x + cw, cv_y + ch);
}

static void handle_sketch_click(Window *w, int x, int y) {
    if (!sketch_inited) sketch_clear();
    int bx = w->x + 1, by = w->y + TITLEBAR_H, bw = w->w - 2, bh = w->h - TITLEBAR_H - 1;
    if (y >= by + 8 && y < by + 40) {
        for (int i = 0; i < 6; i++) {
            int cx = bx + 26 + i * 28;
            if (abs(x - cx) <= 11 && abs(y - (by + 24)) <= 11) {
                sketch_color = sketch_palette[i];
                mark_dirty_rect(w->x, w->y, w->x + w->w, w->y + w->h);
                return;
            }
        }
        int bvals[3] = { 2, 4, 8 };
        for (int i = 0; i < 3; i++) {
            int sx = bx + 206 + i * 32;
            if (x >= sx && x < sx + 26) {
                sketch_brush = bvals[i];
                mark_dirty_rect(w->x, w->y, w->x + w->w, w->y + w->h);
                return;
            }
        }
        if (x >= bx + bw - 138 && x < bx + bw - 82) {
            sketch_save_ppm();
            return;
        }
        if (x >= bx + bw - 74 && x < bx + bw - 18) {
            sketch_clear();
            mark_dirty_rect(w->x, w->y, w->x + w->w, w->y + w->h);
            return;
        }
    }
    int cv_x = bx + 10, cv_y = by + 46;
    int cw = bw - 20; if (cw > SKETCH_W) cw = SKETCH_W;
    int ch = bh - 56; if (ch > SKETCH_H) ch = SKETCH_H;
    if (x >= cv_x && x < cv_x + cw && y >= cv_y && y < cv_y + ch) {
        sketch_drawing = true;
        sketch_prev_x = -1; sketch_prev_y = -1;
        sketch_stroke_to(x - cv_x, y - cv_y);
        mark_dirty_rect(cv_x, cv_y, cv_x + cw, cv_y + ch);
    }
}

#endif /* MOCHI_APPS_MACOS_H */
