/*
 * MochiOS macOS-Style Shell Overlays & Application Starter (GPLv3)
 * Included by mochi-desktop.c:
 *   - Multi-menu top Menu Bar (MochiOS, File, Edit, View, Window)
 *   - Launchpad full-screen Application Starter (10 built-in + /Applications/*.app scan)
 *   - Control Center floating Liquid Glass panel
 *   - Mission Control / Expose window overview
 *   - App Switcher HUD (Alt+Tab)
 *   - Lock Screen & Desktop Right-Click Context Menu
 *   - Window snapping (Tile Left / Tile Right / Center), IPC FIFO (/run/mochi-desktop.ctl)
 *   - Toast Notifications
 */
#ifndef MOCHI_MACOS_SHELL_H
#define MOCHI_MACOS_SHELL_H

/* ─── Shell Overlay State (active_menu declared in mochi-desktop.c) ──────── */
static bool launchpad_open = false;
static char launchpad_query[64] = "";
static bool control_center_open = false;
static bool mission_control_open = false;
static bool lock_screen_open = false;
static bool ctx_menu_open = false;
static int  ctx_menu_x = 0, ctx_menu_y = 0;
static bool switcher_open = false;
static int  switcher_idx = 0;
static int  resize_win = -1;
static int  resize_start_x = 0, resize_start_y = 0;
static int  resize_orig_w = 0, resize_orig_h = 0;
static long long last_title_click_ms = 0;
static int  last_title_click_win = -1;
static int  ipc_fd = -1;
static char ipc_path[64] = "";

/* ─── Starter App Registry (used by Launchpad, Dock, Spotlight, Switcher) ─── */
typedef struct {
    AppType app;
    const char *name;
    const char *glyph;
    const char *category;
    uint32_t color;
} StarterAppInfo;

static const StarterAppInfo starter_apps[APP_COUNT] = {
    { APP_TERMINAL, "Terminal",         ">_", "Utilities",    0xFF2B223Eu },
    { APP_FILES,    "Finder",           "[]", "System",       0xFF446BA8u },
    { APP_SYSTEM,   "About MochiOS",    "i",  "System",       0xFF884478u },
    { APP_NOTES,    "Notes",            "Aa", "Productivity", 0xFF9E7B3Cu },
    { APP_CALC,     "Calculator",       "+=", "Utilities",    0xFF8E3F62u },
    { APP_SETTINGS, "System Settings",  "{}", "System",       0xFF524B72u },
    { APP_MONITOR,  "Activity Monitor", "Hz", "Utilities",    0xFF287A78u },
    { APP_CLOCK,    "Clock",            "()", "Utilities",    0xFF3E5A8Cu },
    { APP_CALENDAR, "Calendar",         "31", "Productivity", 0xFF9C4652u },
    { APP_SKETCH,   "Sketch",           "//", "Creativity",   0xFF6B489Cu }
};

/* ─── Dynamic /Applications/*.app Bundle Registry ─────────────────────────── */
#define MAX_CUSTOM_APPS 12
typedef struct {
    char name[48];
    char category[24];
    char exec_path[384];
    char bundle_path[320];
    char glyph[4];
    uint32_t color;
} CustomAppEntry;

static CustomAppEntry custom_apps[MAX_CUSTOM_APPS];

static long long monotonic_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + (long long)(ts.tv_nsec / 1000000L);
}

static void close_all_overlays(void) {
    active_menu = -1;
    spotlight_open = false;
    launchpad_open = false;
    control_center_open = false;
    mission_control_open = false;
    ctx_menu_open = false;
    switcher_open = false;
}

static void tile_window_left(int idx) {
    if (idx < 0 || idx >= APP_COUNT) return;
    Window *w = &wins[idx];
    w->maximized = false;
    w->x = 12;
    w->y = MENUBAR_H + 8;
    w->w = (fb_w - 32) / 2;
    w->h = fb_h - MENUBAR_H - DOCK_H - DOCK_MARGIN_B - 20;
    if (idx == APP_TERMINAL) term_update_winsize();
    mark_dirty_full();
}

static void tile_window_right(int idx) {
    if (idx < 0 || idx >= APP_COUNT) return;
    Window *w = &wins[idx];
    w->maximized = false;
    int half = (fb_w - 32) / 2;
    w->x = 12 + half + 8;
    w->y = MENUBAR_H + 8;
    w->w = half;
    w->h = fb_h - MENUBAR_H - DOCK_H - DOCK_MARGIN_B - 20;
    if (idx == APP_TERMINAL) term_update_winsize();
    mark_dirty_full();
}

static void center_window(int idx) {
    if (idx < 0 || idx >= APP_COUNT) return;
    Window *w = &wins[idx];
    w->maximized = false;
    w->x = (fb_w - w->w) / 2;
    w->y = MENUBAR_H + (fb_h - MENUBAR_H - DOCK_H - DOCK_MARGIN_B - w->h) / 2;
    if (w->y < MENUBAR_H + 6) w->y = MENUBAR_H + 6;
    mark_dirty_full();
}

static void cycle_next_window(void) {
    for (int step = 1; step <= APP_COUNT; step++) {
        int cand = (focused_win + step + APP_COUNT) % APP_COUNT;
        if (wins[cand].open && !wins[cand].minimized) {
            focus_window(cand);
            return;
        }
    }
}

static void launch_starter_app(AppType app) {
    close_all_overlays();
    if (app == APP_MONITOR) refresh_activity_monitor();
    if (app == APP_CALENDAR && !cal_inited) cal_init_today();
    if (app == APP_SKETCH && !sketch_inited) sketch_clear();
    focus_window((int)app);
    mark_dirty_full();
}

/* ─── .app Bundle Parsing & Dynamic Discovery (/Applications/*.app) ───────── */
static bool str_ieq(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

static bool has_app_suffix(const char *name) {
    size_t l = strlen(name);
    return l > 4 && str_ieq(name + l - 4, ".app");
}

static int match_builtin_app_name(const char *raw) {
    if (!raw || !*raw) return -1;
    char buf[64];
    snprintf(buf, sizeof(buf), "%.63s", raw);
    size_t l = strlen(buf);
    if (l > 4 && str_ieq(buf + l - 4, ".app")) buf[l - 4] = '\0';

    for (int i = 0; i < APP_COUNT; i++) {
        if (str_ieq(buf, starter_apps[i].name)) return i;
    }
    if (str_ieq(buf, "files") || str_ieq(buf, "filemanager")) return APP_FILES;
    if (str_ieq(buf, "about") || str_ieq(buf, "system") || str_ieq(buf, "about-mochios")) return APP_SYSTEM;
    if (str_ieq(buf, "calc")) return APP_CALC;
    if (str_ieq(buf, "settings") || str_ieq(buf, "preferences") || str_ieq(buf, "system-settings")) return APP_SETTINGS;
    if (str_ieq(buf, "monitor") || str_ieq(buf, "activity") || str_ieq(buf, "activity-monitor")) return APP_MONITOR;
    if (str_ieq(buf, "paint") || str_ieq(buf, "draw")) return APP_SKETCH;
    if (str_ieq(buf, "term") || str_ieq(buf, "bash") || str_ieq(buf, "shell")) return APP_TERMINAL;
    if (str_ieq(buf, "timer") || str_ieq(buf, "stopwatch")) return APP_CLOCK;
    return -1;
}

static bool plist_extract_string(const char *xml, const char *key, char *out, size_t out_sz) {
    if (!xml || !key || !out || out_sz == 0) return false;
    char tag[96];
    snprintf(tag, sizeof(tag), "<key>%.64s</key>", key);
    const char *p = strstr(xml, tag);
    if (!p) return false;
    p += strlen(tag);
    const char *s0 = strstr(p, "<string>");
    if (!s0) return false;
    s0 += 8;
    const char *s1 = strstr(s0, "</string>");
    if (!s1 || s1 <= s0) return false;
    size_t len = (size_t)(s1 - s0);
    if (len >= out_sz) len = out_sz - 1;
    memcpy(out, s0, len);
    out[len] = '\0';
    return true;
}

static void launch_exec_in_terminal(const char *exec_path, const char *label) {
    launch_starter_app(APP_TERMINAL);
    char cmd[512];
    /* Single-quote escape exec_path safely for bash */
    size_t pos = 0;
    cmd[pos++] = '\'';
    for (const char *p = exec_path; *p && pos + 8 < sizeof(cmd); p++) {
        if (*p == '\'') {
            memcpy(&cmd[pos], "'\\''", 4);
            pos += 4;
        } else {
            cmd[pos++] = *p;
        }
    }
    cmd[pos++] = '\'';
    cmd[pos++] = '\n';
    cmd[pos] = '\0';
    term_write(cmd, pos);
    char msg[96];
    snprintf(msg, sizeof(msg), "Launched %.72s", label ? label : exec_path);
    show_toast(msg);
}

static void scan_application_bundles(void) {
    static const uint32_t custom_colors[6] = {
        0xFF3E6C8Au, 0xFF7B4A84u, 0xFF3B7E6Eu, 0xFF8C5A3Eu, 0xFF565E96u, 0xFF8C3F5Eu
    };
    custom_app_count = 0;
    DIR *d = opendir("/Applications");
    if (!d) return;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && custom_app_count < MAX_CUSTOM_APPS) {
        if (!has_app_suffix(ent->d_name)) continue;

        char bpath[320];
        snprintf(bpath, sizeof(bpath), "/Applications/%.290s", ent->d_name);
        struct stat st;
        if (stat(bpath, &st) != 0 || !S_ISDIR(st.st_mode)) continue;

        char base_name[48];
        size_t nl = strlen(ent->d_name);
        size_t base_l = nl > 4 ? nl - 4 : nl;
        if (base_l >= sizeof(base_name)) base_l = sizeof(base_name) - 1;
        memcpy(base_name, ent->d_name, base_l);
        base_name[base_l] = '\0';

        char plist_path[384];
        snprintf(plist_path, sizeof(plist_path), "%.310s/Contents/Info.plist", bpath);
        char plist_buf[2048] = "";
        FILE *pf = fopen(plist_path, "r");
        if (pf) {
            size_t n = fread(plist_buf, 1, sizeof(plist_buf) - 1, pf);
            plist_buf[n] = '\0';
            fclose(pf);
        }

        char builtin_id[48] = "";
        if (plist_extract_string(plist_buf, "MochiBuiltinApp", builtin_id, sizeof(builtin_id)) &&
            match_builtin_app_name(builtin_id) >= 0) {
            continue;
        }

        char disp_name[48] = "";
        if (!plist_extract_string(plist_buf, "CFBundleName", disp_name, sizeof(disp_name))) {
            snprintf(disp_name, sizeof(disp_name), "%s", base_name);
        }
        if (match_builtin_app_name(disp_name) >= 0 || match_builtin_app_name(base_name) >= 0) {
            continue;
        }

        char exec_name[64] = "";
        if (!plist_extract_string(plist_buf, "CFBundleExecutable", exec_name, sizeof(exec_name))) {
            snprintf(exec_name, sizeof(exec_name), "%s", base_name);
        }

        char exec_full[384];
        snprintf(exec_full, sizeof(exec_full), "%.290s/Contents/MacOS/%.63s", bpath, exec_name);
        if (access(exec_full, X_OK) != 0) continue;

        CustomAppEntry *ca = &custom_apps[custom_app_count];
        memset(ca, 0, sizeof(*ca));
        snprintf(ca->name, sizeof(ca->name), "%.47s", disp_name);
        if (!plist_extract_string(plist_buf, "LSApplicationCategoryType", ca->category, sizeof(ca->category))) {
            snprintf(ca->category, sizeof(ca->category), "App Bundle");
        }
        snprintf(ca->exec_path, sizeof(ca->exec_path), "%.383s", exec_full);
        snprintf(ca->bundle_path, sizeof(ca->bundle_path), "%.319s", bpath);
        ca->glyph[0] = (char)toupper((unsigned char)disp_name[0]);
        ca->glyph[1] = disp_name[1] ? (char)tolower((unsigned char)disp_name[1]) : '+';
        ca->glyph[2] = '\0';
        ca->color = custom_colors[custom_app_count % 6];
        custom_app_count++;
    }
    closedir(d);
}

static bool launch_app_bundle_path(const char *bundle_path) {
    if (!bundle_path || !*bundle_path) return false;
    const char *base = strrchr(bundle_path, '/');
    base = base ? (base + 1) : bundle_path;
    if (!has_app_suffix(base)) return false;

    char plist_path[512];
    snprintf(plist_path, sizeof(plist_path), "%.460s/Contents/Info.plist", bundle_path);
    char plist_buf[2048] = "";
    FILE *pf = fopen(plist_path, "r");
    if (pf) {
        size_t n = fread(plist_buf, 1, sizeof(plist_buf) - 1, pf);
        plist_buf[n] = '\0';
        fclose(pf);
    }

    char builtin_id[48] = "";
    if (plist_extract_string(plist_buf, "MochiBuiltinApp", builtin_id, sizeof(builtin_id))) {
        int b = match_builtin_app_name(builtin_id);
        if (b >= 0) {
            launch_starter_app((AppType)b);
            char msg[96];
            snprintf(msg, sizeof(msg), "Opened %.72s", starter_apps[b].name);
            show_toast(msg);
            return true;
        }
    }

    int b = match_builtin_app_name(base);
    if (b >= 0) {
        launch_starter_app((AppType)b);
        char msg[96];
        snprintf(msg, sizeof(msg), "Opened %.72s", starter_apps[b].name);
        show_toast(msg);
        return true;
    }

    char disp_name[48] = "";
    if (!plist_extract_string(plist_buf, "CFBundleName", disp_name, sizeof(disp_name))) {
        snprintf(disp_name, sizeof(disp_name), "%.47s", base);
    }
    char exec_name[64] = "";
    if (!plist_extract_string(plist_buf, "CFBundleExecutable", exec_name, sizeof(exec_name))) {
        size_t bl = strlen(base);
        size_t cp = bl > 4 ? bl - 4 : bl;
        if (cp >= sizeof(exec_name)) cp = sizeof(exec_name) - 1;
        memcpy(exec_name, base, cp);
        exec_name[cp] = '\0';
    }
    char exec_full[512];
    snprintf(exec_full, sizeof(exec_full), "%.410s/Contents/MacOS/%.63s", bundle_path, exec_name);
    if (access(exec_full, X_OK) == 0) {
        launch_exec_in_terminal(exec_full, disp_name);
        return true;
    }
    return false;
}

static bool launch_app_by_name(const char *query) {
    if (!query || !*query) return false;
    if (str_ieq(query, "launchpad")) { close_all_overlays(); launchpad_open = true; mark_dirty_full(); return true; }
    if (str_ieq(query, "mission") || str_ieq(query, "mission-control")) {
        close_all_overlays(); mission_control_open = true; mark_dirty_full(); return true;
    }
    if (str_ieq(query, "control") || str_ieq(query, "control-center")) {
        close_all_overlays(); control_center_open = true; mark_dirty_full(); return true;
    }
    if (str_ieq(query, "spotlight")) { close_all_overlays(); spotlight_open = true; mark_dirty_full(); return true; }
    if (str_ieq(query, "lock") || str_ieq(query, "lockscreen")) {
        close_all_overlays(); lock_screen_open = true; mark_dirty_full(); return true;
    }

    int b = match_builtin_app_name(query);
    if (b >= 0) {
        launch_starter_app((AppType)b);
        return true;
    }

    for (int i = 0; i < custom_app_count; i++) {
        if (str_ieq(query, custom_apps[i].name) || strcasestr_simple(custom_apps[i].name, query)) {
            launch_exec_in_terminal(custom_apps[i].exec_path, custom_apps[i].name);
            return true;
        }
    }

    char try_path[384];
    snprintf(try_path, sizeof(try_path), "/Applications/%.280s%s", query, has_app_suffix(query) ? "" : ".app");
    struct stat st;
    if (stat(try_path, &st) == 0 && S_ISDIR(st.st_mode)) {
        return launch_app_bundle_path(try_path);
    }
    return false;
}

/* ─── Desktop Control IPC FIFO (/run/mochi-desktop.ctl) for `open` CLI ────── */
static void init_desktop_ipc(void) {
    const char *cands[2] = { "/run/mochi-desktop.ctl", "/tmp/mochi-desktop.ctl" };
    for (int i = 0; i < 2; i++) {
        unlink(cands[i]);
        if (mkfifo(cands[i], 0666) == 0 || errno == EEXIST) {
            int fd = open(cands[i], O_RDWR | O_NONBLOCK);
            if (fd >= 0) {
                ipc_fd = fd;
                snprintf(ipc_path, sizeof(ipc_path), "%.63s", cands[i]);
                return;
            }
        }
    }
}

static void cleanup_desktop_ipc(void) {
    if (ipc_fd >= 0) {
        close(ipc_fd);
        ipc_fd = -1;
    }
    if (ipc_path[0]) {
        unlink(ipc_path);
        ipc_path[0] = '\0';
    }
}

static void handle_ipc_command(char *line) {
    while (*line == ' ' || *line == '\t') line++;
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n' || line[len - 1] == ' ')) {
        line[--len] = '\0';
    }
    if (len == 0) return;

    if (strncmp(line, "open ", 5) == 0) {
        const char *arg = line + 5;
        while (*arg == ' ') arg++;
        struct stat st;
        if (stat(arg, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                if (has_app_suffix(arg) && launch_app_bundle_path(arg)) return;
                fm_load_dir(arg);
                launch_starter_app(APP_FILES);
                return;
            }
            if (S_ISREG(st.st_mode)) {
                char dirbuf[512];
                snprintf(dirbuf, sizeof(dirbuf), "%.511s", arg);
                char *sl = strrchr(dirbuf, '/');
                const char *fname = sl ? (sl + 1) : arg;
                if (sl) {
                    if (sl == dirbuf) dirbuf[1] = '\0';
                    else *sl = '\0';
                    fm_load_dir(dirbuf);
                } else {
                    fm_load_dir("/");
                }
                for (int i = 0; i < fm_count; i++) {
                    if (strcmp(fm_entries[i].name, fname) == 0) {
                        fm_open_entry(i);
                        break;
                    }
                }
                launch_starter_app(APP_FILES);
                return;
            }
        }
        if (!launch_app_by_name(arg)) {
            char msg[96];
            snprintf(msg, sizeof(msg), "App not found: %.70s", arg);
            show_toast(msg);
        }
    } else if (strncmp(line, "toast ", 6) == 0) {
        show_toast(line + 6);
    } else if (strncmp(line, "wallpaper ", 10) == 0) {
        set_wallpaper_theme(atoi(line + 10));
    } else if (strncmp(line, "glass ", 6) == 0) {
        int m = atoi(line + 6);
        if (m >= 0 && m < 3) { apply_glass_preset(m); show_toast(active_glass_name()); }
    } else if (strncmp(line, "font ", 5) == 0) {
        int f = atoi(line + 5);
        if (f >= 0 && f < UI_FONT_COUNT) { select_ui_font(f); show_toast(active_font_name()); }
    } else if (strcmp(line, "rescan") == 0) {
        scan_application_bundles();
        char msg[80];
        snprintf(msg, sizeof(msg), "Scanned /Applications (%d custom)", custom_app_count);
        show_toast(msg);
    } else {
        launch_app_by_name(line);
    }
}

static void poll_desktop_ipc(void) {
    if (ipc_fd < 0) return;
    char buf[512];
    ssize_t n = read(ipc_fd, buf, sizeof(buf) - 1);
    if (n <= 0) return;
    buf[n] = '\0';
    char *saveptr = NULL;
    for (char *tok = strtok_r(buf, "\n", &saveptr); tok; tok = strtok_r(NULL, "\n", &saveptr)) {
        handle_ipc_command(tok);
    }
}

/* ─── Shared Top Menu Bar Right-Side Layout Helper ────────────────────────── */
static void get_menubar_right_layout(const char *clk_s, const char *ram_s,
                                     int *x_ram, int *x_sr, int *x_cc, int *x_clk) {
    int clk_w = ui_text_width(clk_s);
    int cc_w  = ui_text_width("Control");
    int sr_w  = ui_text_width("Search");
    int ram_w = ui_text_width(ram_s);
    *x_clk = fb_w - clk_w - 14;
    *x_cc  = *x_clk - cc_w - 18;
    *x_sr  = *x_cc  - sr_w - 18;
    *x_ram = *x_sr  - ram_w - 18;
}

/* ─── Multi-Menu Top Menu Bar Dropdowns ───────────────────────────────────── */
typedef struct {
    const char *label;
    int x0, x1;
    int count;
    const char *items[9];
} MenuSpec;

static const MenuSpec top_menus[5] = {
    { "MochiOS", 6, 98, 8, {
        "About This MochiOS", "System Settings...", "Launchpad (Apps)",
        "Mission Control", "Lock Screen", "Exit to Text Shell",
        "Reboot System", "Shut Down"
    }},
    { "File", 268, 308, 6, {
        "New Terminal", "New Finder Window", "New Note",
        "Open /Applications", "Open GLSL Shaders", "Close Window (Alt+W)"
    }},
    { "Edit", 310, 350, 6, {
        "Clear Terminal", "Clear Sketch", "Save Notes",
        "Font: Inter Variable", "Font: Google Sans", "Font: Noto Sans"
    }},
    { "View", 352, 396, 7, {
        "Launchpad (Alt+L)", "Mission Control (Alt+M)", "Control Center (Alt+C)",
        "Spotlight (Alt+Space)", "Glass: Liquid", "Glass: Crystal", "Glass: Frosted"
    }},
    { "Window", 398, 464, 7, {
        "Minimize", "Zoom / Maximize", "Tile Left Half",
        "Tile Right Half", "Center Window", "Next Window (Alt+Tab)",
        "Activity Monitor"
    }}
};

static void get_menu_dropdown_rect(int m, int *mx, int *my, int *mw, int *mh) {
    const MenuSpec *ms = &top_menus[m];
    *mw = 224;
    *mh = ms->count * 24 + 14;
    *mx = ms->x0;
    *my = MENUBAR_H + 4;
    if (*mx + *mw > fb_w - 8) *mx = fb_w - *mw - 8;
}

static void execute_top_menu_item(int m, int idx) {
    active_menu = -1;
    if (m == 0) {
        if (idx == 0) launch_starter_app(APP_SYSTEM);
        else if (idx == 1) launch_starter_app(APP_SETTINGS);
        else if (idx == 2) { close_all_overlays(); launchpad_open = true; }
        else if (idx == 3) { close_all_overlays(); mission_control_open = true; }
        else if (idx == 4) { close_all_overlays(); lock_screen_open = true; }
        else if (idx == 5) g_running = 0;
        else if (idx == 6) { sync(); reboot(RB_AUTOBOOT); }
        else if (idx == 7) { sync(); reboot(RB_POWER_OFF); }
    } else if (m == 1) {
        if (idx == 0) launch_starter_app(APP_TERMINAL);
        else if (idx == 1) { fm_load_dir("/"); launch_starter_app(APP_FILES); }
        else if (idx == 2) launch_starter_app(APP_NOTES);
        else if (idx == 3) { fm_load_dir("/Applications"); launch_starter_app(APP_FILES); }
        else if (idx == 4) { fm_load_dir("/System/Library/Shaders"); launch_starter_app(APP_FILES); }
        else if (idx == 5 && focused_win >= 0) { wins[focused_win].open = false; }
    } else if (m == 2) {
        if (idx == 0) { focus_window(APP_TERMINAL); term_write("printf '\\033[2J\\033[H'\n", 23); }
        else if (idx == 1) { sketch_clear(); show_toast("Cleared Sketch canvas"); }
        else if (idx == 2) {
            FILE *f = fopen("/tmp/mochi-notes.txt", "w");
            if (f) { fwrite(notes_buf, 1, (size_t)notes_len, f); fclose(f); show_toast("Saved /tmp/mochi-notes.txt"); }
        }
        else if (idx == 3) { select_ui_font(0); show_toast("Font: Inter Variable"); }
        else if (idx == 4) { select_ui_font(1); show_toast("Font: Google Sans"); }
        else if (idx == 5) { select_ui_font(2); show_toast("Font: Noto Sans"); }
    } else if (m == 3) {
        if (idx == 0) { close_all_overlays(); launchpad_open = true; }
        else if (idx == 1) { close_all_overlays(); mission_control_open = true; }
        else if (idx == 2) { close_all_overlays(); control_center_open = true; }
        else if (idx == 3) { close_all_overlays(); spotlight_open = true; }
        else if (idx == 4) { apply_glass_preset(0); show_toast("Shader: Liquid Glass"); }
        else if (idx == 5) { apply_glass_preset(1); show_toast("Shader: Crystal Glass"); }
        else if (idx == 6) { apply_glass_preset(2); show_toast("Shader: Frosted Glass"); }
    } else if (m == 4) {
        if (idx == 0 && focused_win >= 0) wins[focused_win].minimized = true;
        else if (idx == 1 && focused_win >= 0) toggle_maximize(focused_win);
        else if (idx == 2 && focused_win >= 0) tile_window_left(focused_win);
        else if (idx == 3 && focused_win >= 0) tile_window_right(focused_win);
        else if (idx == 4 && focused_win >= 0) center_window(focused_win);
        else if (idx == 5) cycle_next_window();
        else if (idx == 6) launch_starter_app(APP_MONITOR);
    }
    mark_dirty_full();
}

static void draw_active_menu_dropdown(void) {
    if (active_menu < 0 || active_menu >= 5) return;
    const MenuSpec *ms = &top_menus[active_menu];
    int mx, my, mw, mh;
    get_menu_dropdown_rect(active_menu, &mx, &my, &mw, &mh);
    draw_shadow(mx, my, mw, mh, 10, 10);
    fill_frosted_rect(mx, my, mw, mh, 10, 0xEA1E172Bu);
    for (int i = 0; i < ms->count; i++) {
        int iy = my + 7 + i * 24;
        if (mouse_x >= mx + 6 && mouse_x < mx + mw - 6 && mouse_y >= iy && mouse_y < iy + 22) {
            fill_rounded_rect(mx + 6, iy, mw - 12, 22, 5, 0x77F9A8C9u);
        }
        uint32_t col = (active_menu == 0 && i >= 5) ? COL_SAKURA : COL_TEXT_HI;
        draw_text(mx + 14, iy + 3, ms->items[i], col);
    }
}

/* ─── Launchpad (Full-Screen macOS Application Starter) ───────────────────── */
static void draw_launchpad(void) {
    if (!launchpad_open) return;
    reset_clip();
    /* Dark blurred Liquid Glass scrim over entire screen */
    for (int y = 0; y < fb_h; y++) {
        uint32_t *dst = &backbuf[y * fb_w];
        uint32_t *src = &wallpaper_blur[y * fb_w];
        for (int x = 0; x < fb_w; x++) {
            uint32_t c = src[x];
            uint32_t rr = (((c >> 16) & 0xFFu) * 115u + 16u * 140u) >> 8;
            uint32_t gg = (((c >> 8) & 0xFFu) * 115u + 12u * 140u) >> 8;
            uint32_t bb = ((c & 0xFFu) * 115u + 26u * 140u) >> 8;
            dst[x] = 0xFF000000u | (rr << 16) | (gg << 8) | bb;
        }
    }

    const char *title = "MochiOS Applications";
    draw_text((fb_w - ui_text_width(title)) / 2, MENUBAR_H + 20, title, COL_TEXT_HI);

    /* Search pill */
    int sw = 360, sx = (fb_w - sw) / 2, sy = MENUBAR_H + 50;
    fill_frosted_rect(sx, sy, sw, 34, 10, 0xCC1E172Bu);
    if (launchpad_query[0]) draw_text(sx + 14, sy + 9, launchpad_query, COL_TEXT_HI);
    else draw_text(sx + 14, sy + 9, "Search applications (Enter to launch, Esc to close)...", COL_TEXT_DIM);

    /* 5-column Grid of Built-in + Discovered /Applications/*.app Bundles */
    int cols = 5, tile_w = 136, tile_h = 116, gap_x = 24, gap_y = 20;
    int grid_w = cols * tile_w + (cols - 1) * gap_x;
    int gx0 = (fb_w - grid_w) / 2;
    int gy0 = sy + 56;
    int total_apps = APP_COUNT + custom_app_count;
    int max_tiles = (fb_h >= 680) ? 15 : 10;

    int shown = 0;
    for (int i = 0; i < total_apps && shown < max_tiles; i++) {
        const char *name = (i < APP_COUNT) ? starter_apps[i].name : custom_apps[i - APP_COUNT].name;
        const char *cat  = (i < APP_COUNT) ? starter_apps[i].category : custom_apps[i - APP_COUNT].category;
        const char *gl   = (i < APP_COUNT) ? starter_apps[i].glyph : custom_apps[i - APP_COUNT].glyph;
        uint32_t col_bg  = (i < APP_COUNT) ? starter_apps[i].color : custom_apps[i - APP_COUNT].color;

        if (launchpad_query[0] && !strcasestr_simple(name, launchpad_query) &&
            !strcasestr_simple(cat, launchpad_query)) continue;
        int col = shown % cols;
        int row = shown / cols;
        int tx = gx0 + col * (tile_w + gap_x);
        int ty = gy0 + row * (tile_h + gap_y);
        bool hov = (mouse_x >= tx && mouse_x < tx + tile_w && mouse_y >= ty && mouse_y < ty + tile_h);

        fill_frosted_rect(tx, ty, tile_w, tile_h, 16, hov ? 0xD4322648u : 0xA81D162Au);
        if (hov) stroke_rounded_rect(tx, ty, tile_w, tile_h, 16, COL_SAKURA);

        /* Centered macOS rounded squircle icon */
        int ix = tx + (tile_w - 54) / 2, iy = ty + 12;
        fill_rounded_rect(ix, iy, 54, 54, 14, col_bg);
        stroke_rounded_rect(ix, iy, 54, 54, 14, 0x60FFFFFFu);
        draw_text(ix + (54 - ui_text_width(gl)) / 2, iy + 18, gl, COL_TEXT_HI);

        set_clip(tx + 4, ty + 72, tile_w - 8, 40);
        int nw = ui_text_width(name);
        draw_text(tx + (nw < tile_w - 8 ? (tile_w - nw) / 2 : 6), ty + 74, name, COL_TEXT_HI);
        int cw = ui_text_width(cat);
        draw_text(tx + (cw < tile_w - 8 ? (tile_w - cw) / 2 : 6), ty + 93, cat, COL_TEXT_DIM);
        reset_clip();
        shown++;
    }

    if (shown == 0) {
        const char *none = "No matching applications in /Applications";
        draw_text((fb_w - ui_text_width(none)) / 2, gy0 + 60, none, COL_TEXT_DIM);
    }

    char hint[128];
    snprintf(hint, sizeof(hint),
             "Bundles: /Applications/*.app (%d built-in, %d custom)   |   CLI: open -a <App>",
             APP_COUNT, custom_app_count);
    draw_text((fb_w - ui_text_width(hint)) / 2, fb_h - 32, hint, COL_TEXT_DIM);
}

static bool handle_launchpad_click(int x, int y) {
    int sw = 360, sx = (fb_w - sw) / 2, sy = MENUBAR_H + 50;
    if (x >= sx && x < sx + sw && y >= sy && y < sy + 34) {
        return true; /* Keep Launchpad open when clicking search pill */
    }

    int cols = 5, tile_w = 136, tile_h = 116, gap_x = 24, gap_y = 20;
    int grid_w = cols * tile_w + (cols - 1) * gap_x;
    int gx0 = (fb_w - grid_w) / 2;
    int gy0 = sy + 56;
    int total_apps = APP_COUNT + custom_app_count;
    int max_tiles = (fb_h >= 680) ? 15 : 10;

    int shown = 0;
    for (int i = 0; i < total_apps && shown < max_tiles; i++) {
        const char *name = (i < APP_COUNT) ? starter_apps[i].name : custom_apps[i - APP_COUNT].name;
        const char *cat  = (i < APP_COUNT) ? starter_apps[i].category : custom_apps[i - APP_COUNT].category;
        if (launchpad_query[0] && !strcasestr_simple(name, launchpad_query) &&
            !strcasestr_simple(cat, launchpad_query)) continue;
        int col = shown % cols;
        int row = shown / cols;
        int tx = gx0 + col * (tile_w + gap_x);
        int ty = gy0 + row * (tile_h + gap_y);
        if (x >= tx && x < tx + tile_w && y >= ty && y < ty + tile_h) {
            launchpad_query[0] = '\0';
            if (i < APP_COUNT) launch_starter_app(starter_apps[i].app);
            else launch_exec_in_terminal(custom_apps[i - APP_COUNT].exec_path, custom_apps[i - APP_COUNT].name);
            return true;
        }
        shown++;
    }
    launchpad_open = false;
    launchpad_query[0] = '\0';
    mark_dirty_full();
    return true;
}

static bool launch_launchpad_first_match(void) {
    int total_apps = APP_COUNT + custom_app_count;
    for (int i = 0; i < total_apps; i++) {
        const char *name = (i < APP_COUNT) ? starter_apps[i].name : custom_apps[i - APP_COUNT].name;
        const char *cat  = (i < APP_COUNT) ? starter_apps[i].category : custom_apps[i - APP_COUNT].category;
        if (launchpad_query[0] && !strcasestr_simple(name, launchpad_query) &&
            !strcasestr_simple(cat, launchpad_query)) continue;
        launchpad_query[0] = '\0';
        if (i < APP_COUNT) launch_starter_app(starter_apps[i].app);
        else launch_exec_in_terminal(custom_apps[i - APP_COUNT].exec_path, custom_apps[i - APP_COUNT].name);
        return true;
    }
    return false;
}

/* ─── App Switcher HUD (Alt+Tab) ──────────────────────────────────────────── */
static void switcher_step(int dir) {
    if (!switcher_open) {
        switcher_open = true;
        switcher_idx = (focused_win >= 0 && focused_win < APP_COUNT) ? focused_win : 0;
    }
    for (int step = 1; step <= APP_COUNT; step++) {
        int cand = (switcher_idx + dir * step + APP_COUNT * 2) % APP_COUNT;
        if (wins[cand].open) {
            switcher_idx = cand;
            mark_dirty_full();
            return;
        }
    }
    switcher_idx = (switcher_idx + dir + APP_COUNT) % APP_COUNT;
    mark_dirty_full();
}

static void switcher_commit(void) {
    if (!switcher_open) return;
    switcher_open = false;
    if (switcher_idx >= 0 && switcher_idx < APP_COUNT) {
        launch_starter_app((AppType)switcher_idx);
    } else {
        mark_dirty_full();
    }
}

static void draw_app_switcher(void) {
    if (!switcher_open) return;
    int list[APP_COUNT];
    int n = 0;
    for (int i = 0; i < APP_COUNT; i++) {
        if (wins[i].open) list[n++] = i;
    }
    if (n == 0) {
        for (int i = 0; i < APP_COUNT; i++) list[n++] = i;
    }

    int slot_w = 72;
    int pw = n * slot_w + 28;
    if (pw < 220) pw = 220;
    int ph = 104;
    int px = (fb_w - pw) / 2;
    int py = (fb_h - ph) / 2;

    draw_shadow(px, py, pw, ph, 18, 14);
    fill_frosted_rect(px, py, pw, ph, 18, 0xE61B1528u);

    int row_x = px + (pw - n * slot_w) / 2;
    for (int k = 0; k < n; k++) {
        int ai = list[k];
        int ix = row_x + k * slot_w + 10;
        int iy = py + 16;
        bool sel = (ai == switcher_idx);
        if (sel) {
            fill_rounded_rect(ix - 6, iy - 6, 64, 64, 15, 0x55F9A8C9u);
            stroke_rounded_rect(ix - 6, iy - 6, 64, 64, 15, COL_SAKURA);
        }
        fill_rounded_rect(ix, iy, 52, 52, 13, starter_apps[ai].color);
        stroke_rounded_rect(ix, iy, 52, 52, 13, 0x60FFFFFFu);
        draw_text(ix + (52 - ui_text_width(starter_apps[ai].glyph)) / 2, iy + 17,
                  starter_apps[ai].glyph, COL_TEXT_HI);
    }

    const char *sel_name = (switcher_idx >= 0 && switcher_idx < APP_COUNT)
        ? starter_apps[switcher_idx].name : "";
    draw_text(px + (pw - ui_text_width(sel_name)) / 2, py + ph - 24, sel_name, COL_TEXT_HI);
}

/* ─── Control Center (Top-Right Floating Liquid Glass Panel) ──────────────── */
static void draw_control_center(void) {
    if (!control_center_open) return;
    int cw = 324, ch = 356;
    int cx = fb_w - cw - 12, cy = MENUBAR_H + 8;
    draw_shadow(cx, cy, cw, ch, 16, 12);
    fill_frosted_rect(cx, cy, cw, ch, 16, 0xDF1B1528u);

    draw_text(cx + 16, cy + 12, "Control Center", COL_TEXT_HI);
    draw_text(cx + cw - 102, cy + 12, "MochiOS", COL_SAKURA);

    /* 4 Quick Action Tiles (2x2) */
    const char *qnames[4] = { "Launchpad", "Mission Ctrl", "Lock Screen", "Settings" };
    int qw = (cw - 40) / 2;
    for (int i = 0; i < 4; i++) {
        int qx = cx + 14 + (i % 2) * (qw + 12);
        int qy = cy + 38 + (i / 2) * 38;
        fill_rounded_rect(qx, qy, qw, 30, 8, (i == 0) ? 0x66F9A8C9u : COL_PANEL_BG);
        stroke_rounded_rect(qx, qy, qw, 30, 8, COL_BORDER);
        draw_text(qx + (qw - ui_text_width(qnames[i])) / 2, qy + 7, qnames[i], COL_TEXT_HI);
    }

    /* Glass Shader row */
    int gy = cy + 122;
    draw_text(cx + 16, gy, "GLSL Glass Shader", COL_TEXT_DIM);
    int gw = (cw - 44) / 3;
    for (int i = 0; i < 3; i++) {
        int px = cx + 14 + i * (gw + 8);
        bool sel = (glass_u.mode == i);
        fill_rounded_rect(px, gy + 22, gw, 26, 7, sel ? COL_MINT : COL_PANEL_BG);
        if (!sel) stroke_rounded_rect(px, gy + 22, gw, 26, 7, COL_BORDER);
        draw_text(px + (gw - ui_text_width(glass_mode_pills[i])) / 2, gy + 27,
                  glass_mode_pills[i], sel ? 0xFF171321u : COL_TEXT_HI);
    }

    /* System Font row */
    int fy = gy + 60;
    draw_text(cx + 16, fy, "System Font", COL_TEXT_DIM);
    int fw = (cw - 46) / UI_FONT_COUNT;
    for (int i = 0; i < UI_FONT_COUNT; i++) {
        int px = cx + 14 + i * (fw + 6);
        bool sel = (active_font == i);
        fill_rounded_rect(px, fy + 22, fw, 26, 7, sel ? COL_SAKURA : COL_PANEL_BG);
        if (!sel) stroke_rounded_rect(px, fy + 22, fw, 26, 7, COL_BORDER);
        draw_text(px + (fw - ui_text_width(ui_fonts[i].pill)) / 2, fy + 27,
                  ui_fonts[i].pill, sel ? 0xFF171321u : COL_TEXT_HI);
    }

    /* Wallpaper Theme row */
    int wy = fy + 60;
    draw_text(cx + 16, wy, "Wallpaper Theme", COL_TEXT_DIM);
    int ww = (cw - 46) / WALL_THEME_COUNT;
    for (int i = 0; i < WALL_THEME_COUNT; i++) {
        int px = cx + 14 + i * (ww + 6);
        bool sel = (wall_theme == i);
        fill_rounded_rect(px, wy + 22, ww, 26, 7, sel ? COL_LAVENDER : COL_PANEL_BG);
        if (!sel) stroke_rounded_rect(px, wy + 22, ww, 26, 7, COL_BORDER);
        draw_text(px + (ww - ui_text_width(wall_theme_short[i])) / 2, wy + 27,
                  wall_theme_short[i], sel ? 0xFF171321u : COL_TEXT_HI);
    }

    /* Display Brightness slider */
    int by = wy + 60;
    char br[32];
    snprintf(br, sizeof(br), "Brightness %d%%", (int)(display_brightness * 100.0f + 0.5f));
    draw_text(cx + 16, by, br, COL_TEXT_DIM);
    int sl_w = cw - 32;
    fill_rounded_rect(cx + 16, by + 24, sl_w, 12, 6, COL_PANEL_BG);
    int bfill = (int)((float)sl_w * ((display_brightness - 0.55f) / 0.45f));
    if (bfill < 12) bfill = 12;
    if (bfill > sl_w) bfill = sl_w;
    fill_rounded_rect(cx + 16, by + 24, bfill, 12, 6, COL_SAKURA);
}

static bool handle_control_center_click(int x, int y) {
    int cw = 324, ch = 356;
    int cx = fb_w - cw - 12, cy = MENUBAR_H + 8;
    if (x < cx || x >= cx + cw || y < cy || y >= cy + ch) {
        control_center_open = false;
        mark_dirty_full();
        return false;
    }
    int qw = (cw - 40) / 2;
    for (int i = 0; i < 4; i++) {
        int qx = cx + 14 + (i % 2) * (qw + 12);
        int qy = cy + 38 + (i / 2) * 38;
        if (x >= qx && x < qx + qw && y >= qy && y < qy + 30) {
            control_center_open = false;
            if (i == 0) { close_all_overlays(); launchpad_open = true; }
            else if (i == 1) { close_all_overlays(); mission_control_open = true; }
            else if (i == 2) { close_all_overlays(); lock_screen_open = true; }
            else launch_starter_app(APP_SETTINGS);
            mark_dirty_full();
            return true;
        }
    }
    int gy = cy + 122;
    int gw = (cw - 44) / 3;
    if (y >= gy + 22 && y < gy + 48) {
        for (int i = 0; i < 3; i++) {
            int px = cx + 14 + i * (gw + 8);
            if (x >= px && x < px + gw) { apply_glass_preset(i); return true; }
        }
    }
    int fy = gy + 60;
    int fw = (cw - 46) / UI_FONT_COUNT;
    if (y >= fy + 22 && y < fy + 48) {
        for (int i = 0; i < UI_FONT_COUNT; i++) {
            int px = cx + 14 + i * (fw + 6);
            if (x >= px && x < px + fw) { select_ui_font(i); return true; }
        }
    }
    int wy = fy + 60;
    int ww = (cw - 46) / WALL_THEME_COUNT;
    if (y >= wy + 22 && y < wy + 48) {
        for (int i = 0; i < WALL_THEME_COUNT; i++) {
            int px = cx + 14 + i * (ww + 6);
            if (x >= px && x < px + ww) { set_wallpaper_theme(i); return true; }
        }
    }
    int by = wy + 60;
    int sl_w = cw - 32;
    if (y >= by + 18 && y < by + 42 && x >= cx + 16 && x <= cx + 16 + sl_w) {
        float t = (float)(x - (cx + 16)) / (float)sl_w;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        display_brightness = 0.55f + t * 0.45f;
        render_wallpaper();
        mark_dirty_full();
        return true;
    }
    return true;
}

/* ─── Mission Control / Expose Window Overview ────────────────────────────── */
static void draw_mission_control(void) {
    if (!mission_control_open) return;
    reset_clip();
    fill_rect(0, MENUBAR_H, fb_w, fb_h - MENUBAR_H, 0xB0100C18u);

    const char *hdr = "Mission Control - Open Windows (Click to Focus, Esc to Exit)";
    draw_text((fb_w - ui_text_width(hdr)) / 2, MENUBAR_H + 18, hdr, COL_TEXT_HI);

    int open_idxs[APP_COUNT];
    int nopen = 0;
    for (int i = 0; i < APP_COUNT; i++) {
        if (wins[i].open) open_idxs[nopen++] = i;
    }
    if (nopen == 0) {
        const char *empty = "No open windows - click Launchpad to start an application";
        draw_text((fb_w - ui_text_width(empty)) / 2, fb_h / 2 - 10, empty, COL_TEXT_DIM);
        return;
    }

    int cols = (nopen <= 3) ? nopen : 3;
    int card_w = 320, card_h = 176, gap = 24;
    int total_w = cols * card_w + (cols - 1) * gap;
    int sx = (fb_w - total_w) / 2;
    int sy = MENUBAR_H + 64;

    for (int k = 0; k < nopen; k++) {
        int wi = open_idxs[k];
        int col = k % cols, row = k / cols;
        int cx = sx + col * (card_w + gap);
        int cy = sy + row * (card_h + gap);
        bool hov = (mouse_x >= cx && mouse_x < cx + card_w && mouse_y >= cy && mouse_y < cy + card_h);

        draw_shadow(cx, cy, card_w, card_h, 14, 10);
        fill_frosted_rect(cx, cy, card_w, card_h, 14, hov ? 0xD82A203Eu : 0xC41A1428u);
        if (hov) stroke_rounded_rect(cx, cy, card_w, card_h, 14, COL_SAKURA);

        /* Badge + title + close button */
        fill_rounded_rect(cx + 16, cy + 18, 44, 44, 11, starter_apps[wi].color);
        draw_text(cx + 16 + (44 - ui_text_width(starter_apps[wi].glyph)) / 2, cy + 32,
                  starter_apps[wi].glyph, COL_TEXT_HI);
        draw_text(cx + 72, cy + 22, wins[wi].title, COL_TEXT_HI);
        draw_text(cx + 72, cy + 44, wins[wi].minimized ? "Minimized (click to restore)" : "Active Window", COL_SAKURA);

        /* Close [x] badge */
        fill_rounded_rect(cx + card_w - 34, cy + 14, 22, 22, 6, 0xAA6A2538u);
        draw_text(cx + card_w - 27, cy + 17, "x", COL_TEXT_HI);

        /* Geometry info preview */
        char ginfo[96];
        snprintf(ginfo, sizeof(ginfo), "Geometry: %dx%d at (%d, %d)",
                 wins[wi].w, wins[wi].h, wins[wi].x, wins[wi].y);
        draw_text(cx + 18, cy + 88, ginfo, COL_TEXT_MID);
        draw_text(cx + 18, cy + 114, starter_apps[wi].category, COL_MINT);
    }
}

static bool handle_mission_control_click(int x, int y) {
    int open_idxs[APP_COUNT];
    int nopen = 0;
    for (int i = 0; i < APP_COUNT; i++) if (wins[i].open) open_idxs[nopen++] = i;

    int cols = (nopen <= 3) ? (nopen > 0 ? nopen : 1) : 3;
    int card_w = 320, card_h = 176, gap = 24;
    int total_w = cols * card_w + (cols - 1) * gap;
    int sx = (fb_w - total_w) / 2;
    int sy = MENUBAR_H + 64;

    for (int k = 0; k < nopen; k++) {
        int wi = open_idxs[k];
        int col = k % cols, row = k / cols;
        int cx = sx + col * (card_w + gap);
        int cy = sy + row * (card_h + gap);
        if (x >= cx + card_w - 34 && x < cx + card_w - 12 && y >= cy + 14 && y < cy + 36) {
            wins[wi].open = false;
            mark_dirty_full();
            return true;
        }
        if (x >= cx && x < cx + card_w && y >= cy && y < cy + card_h) {
            mission_control_open = false;
            focus_window(wi);
            mark_dirty_full();
            return true;
        }
    }
    mission_control_open = false;
    mark_dirty_full();
    return true;
}

/* ─── Lock Screen & Desktop Context Menu & Toast Banner ───────────────────── */
static void draw_lock_screen(void) {
    if (!lock_screen_open) return;
    reset_clip();
    memcpy(backbuf, wallpaper_blur, (size_t)fb_w * (size_t)fb_h * sizeof(uint32_t));
    fill_rect(0, 0, fb_w, fb_h, 0x66120D1Cu);

    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    char clk[32], dstr[64];
    if (t) {
        strftime(clk, sizeof(clk), "%H:%M", t);
        strftime(dstr, sizeof(dstr), "%A, %B %d", t);
    } else {
        snprintf(clk, sizeof(clk), "MochiOS");
        snprintf(dstr, sizeof(dstr), "Locked");
    }

    int cw = (int)strlen(clk) * FONT_W * 4;
    draw_text_s((fb_w - cw) / 2, fb_h / 4 - 24, clk, COL_TEXT_HI, 4);
    draw_text((fb_w - ui_text_width(dstr)) / 2, fb_h / 4 + 54, dstr, COL_SAKURA);

    /* Avatar glass pill */
    int pw = 320, ph = 112, px = (fb_w - pw) / 2, py = fb_h / 2 + 12;
    draw_shadow(px, py, pw, ph, 18, 12);
    fill_frosted_rect(px, py, pw, ph, 18, 0xCC1E172Cu);
    draw_circle(px + pw / 2, py + 34, 20, COL_SAKURA);
    draw_circle(px + pw / 2 - 6, py + 32, 2, 0xFF171321u);
    draw_circle(px + pw / 2 + 6, py + 32, 2, 0xFF171321u);
    const char *u = "root@MochiOS";
    const char *h = "Click anywhere or press Enter to unlock";
    draw_text(px + (pw - ui_text_width(u)) / 2, py + 62, u, COL_TEXT_HI);
    draw_text(px + (pw - ui_text_width(h)) / 2, py + 84, h, COL_TEXT_MID);
}

static const char *ctx_items[7] = {
    "New Terminal", "Open Finder", "Launchpad (Apps)",
    "Mission Control", "Next Wallpaper", "System Settings", "About MochiOS"
};

static void draw_context_menu(void) {
    if (!ctx_menu_open) return;
    int mw = 196, mh = 7 * 24 + 14;
    int mx = ctx_menu_x, my = ctx_menu_y;
    if (mx + mw > fb_w - 8) mx = fb_w - mw - 8;
    if (my + mh > fb_h - DOCK_H - 20) my = fb_h - DOCK_H - mh - 20;
    if (my < MENUBAR_H + 4) my = MENUBAR_H + 4;
    draw_shadow(mx, my, mw, mh, 10, 8);
    fill_frosted_rect(mx, my, mw, mh, 10, 0xEA1E172Bu);
    for (int i = 0; i < 7; i++) {
        int iy = my + 7 + i * 24;
        if (mouse_x >= mx + 6 && mouse_x < mx + mw - 6 && mouse_y >= iy && mouse_y < iy + 22) {
            fill_rounded_rect(mx + 6, iy, mw - 12, 22, 5, 0x77F9A8C9u);
        }
        draw_text(mx + 14, iy + 3, ctx_items[i], COL_TEXT_HI);
    }
}

static bool handle_context_menu_click(int x, int y) {
    int mw = 196, mh = 7 * 24 + 14;
    int mx = ctx_menu_x, my = ctx_menu_y;
    if (mx + mw > fb_w - 8) mx = fb_w - mw - 8;
    if (my + mh > fb_h - DOCK_H - 20) my = fb_h - DOCK_H - mh - 20;
    if (my < MENUBAR_H + 4) my = MENUBAR_H + 4;
    ctx_menu_open = false;
    if (x >= mx && x < mx + mw && y >= my && y < my + mh) {
        int idx = (y - (my + 7)) / 24;
        if (idx == 0) launch_starter_app(APP_TERMINAL);
        else if (idx == 1) { fm_load_dir("/"); launch_starter_app(APP_FILES); }
        else if (idx == 2) { close_all_overlays(); launchpad_open = true; mark_dirty_full(); }
        else if (idx == 3) { close_all_overlays(); mission_control_open = true; mark_dirty_full(); }
        else if (idx == 4) set_wallpaper_theme((wall_theme + 1) % WALL_THEME_COUNT);
        else if (idx == 5) launch_starter_app(APP_SETTINGS);
        else if (idx == 6) launch_starter_app(APP_SYSTEM);
        return true;
    }
    mark_dirty_full();
    return false;
}

static void draw_toast(void) {
    if (!toast_msg[0] || time(NULL) > toast_until) return;
    reset_clip();
    int tw = ui_text_width(toast_msg) + 36;
    if (tw < 140) tw = 140;
    int tx = fb_w - tw - 16, ty = MENUBAR_H + 12;
    draw_shadow(tx, ty, tw, 34, 10, 8);
    fill_frosted_rect(tx, ty, tw, 34, 10, 0xE6221A30u);
    draw_circle(tx + 14, ty + 17, 4, COL_SAKURA);
    draw_text(tx + 24, ty + 9, toast_msg, COL_TEXT_HI);
}

#endif /* MOCHI_MACOS_SHELL_H */
