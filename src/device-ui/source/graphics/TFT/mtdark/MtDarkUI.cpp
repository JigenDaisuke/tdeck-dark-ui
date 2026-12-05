#include "graphics/view/TFT/mtdark/MtDarkUI.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

// Fonts: built-in LVGL Montserrat 10/16 carry the LV_SYMBOL_* icons,
// device-ui's generated Montserrat 12/14/20 carry Latin-1/extended (accents, bullet, degree).
LV_FONT_DECLARE(ui_font_montserrat_12)
LV_FONT_DECLARE(ui_font_montserrat_14)
LV_FONT_DECLARE(ui_font_montserrat_20)

namespace mtdark
{

// ============================================================================ palette
namespace col
{
static inline lv_color_t bg() { return lv_color_hex(0x0A0C10); }
static inline lv_color_t bar() { return lv_color_hex(0x0E121B); }
static inline lv_color_t card() { return lv_color_hex(0x131720); }
static inline lv_color_t cardActive() { return lv_color_hex(0x1A2130); }
static inline lv_color_t border() { return lv_color_hex(0x1E2433); }
static inline lv_color_t emerald() { return lv_color_hex(0x00E599); }
static inline lv_color_t emeraldDim() { return lv_color_hex(0x063B2B); }
static inline lv_color_t cyan() { return lv_color_hex(0x38BDF8); }
static inline lv_color_t cyanDim() { return lv_color_hex(0x0B2A3D); }
static inline lv_color_t amber() { return lv_color_hex(0xF59E0B); }
static inline lv_color_t amberDim() { return lv_color_hex(0x332200); }
static inline lv_color_t red() { return lv_color_hex(0xEF4444); }
static inline lv_color_t redDim() { return lv_color_hex(0x3B0A0A); }
static inline lv_color_t text() { return lv_color_hex(0xF1F5F9); }
static inline lv_color_t muted() { return lv_color_hex(0x64748B); }
static inline lv_color_t slate() { return lv_color_hex(0x1E293B); }
static inline lv_color_t plot() { return lv_color_hex(0x07090D); }
} // namespace col

// ============================================================================ geometry
static constexpr int32_t W = 320;
static constexpr int32_t H = 240;
static constexpr int32_t TOP_H = 26;
static constexpr int32_t DOCK_H = 34;
static constexpr int32_t VIEW_H = H - TOP_H - DOCK_H; // 180
static constexpr int32_t PAD = 5;
static constexpr int32_t IN_W = W - 2 * PAD; // 310

static constexpr int SPEC_DB_MIN = -125;
static constexpr int SPEC_DB_MAX = -45;
static constexpr int SPEC_ALERT_DB = -95; // noise floor above this = saturation warning
static constexpr int WF_H = 36;
static constexpr uint16_t MAX_MSGS_PER_CONV = 40;
static constexpr int MAX_RADAR_DOTS = 24;
static constexpr int MAX_NODE_ROWS = 40;

static const lv_font_t *F10 = &lv_font_montserrat_10; // small + symbols
static const lv_font_t *F16 = &lv_font_montserrat_16; // icons
static const lv_font_t *F12 = &ui_font_montserrat_12;
static const lv_font_t *F14 = &ui_font_montserrat_14;
static const lv_font_t *F20 = &ui_font_montserrat_20;

// ============================================================================ helpers
static double haversineKm(double lat1, double lon1, double lat2, double lon2)
{
    const double R = 6371.0, d2r = M_PI / 180.0;
    double dLat = (lat2 - lat1) * d2r, dLon = (lon2 - lon1) * d2r;
    double a = sin(dLat / 2) * sin(dLat / 2) + cos(lat1 * d2r) * cos(lat2 * d2r) * sin(dLon / 2) * sin(dLon / 2);
    return 2 * R * atan2(sqrt(a), sqrt(1 - a));
}

static double bearingDeg(double lat1, double lon1, double lat2, double lon2)
{
    const double d2r = M_PI / 180.0;
    double y = sin((lon2 - lon1) * d2r) * cos(lat2 * d2r);
    double x = cos(lat1 * d2r) * sin(lat2 * d2r) - sin(lat1 * d2r) * cos(lat2 * d2r) * cos((lon2 - lon1) * d2r);
    double b = atan2(y, x) / d2r;
    return fmod(b + 360.0, 360.0);
}

static const char *compass8(double deg)
{
    static const char *names[] = {"N", "NE", "E", "SE", "S", "SO", "O", "NO"};
    return names[(int)((deg + 22.5) / 45.0) % 8];
}

static void fmtAgo(char *buf, size_t len, uint32_t epochNow, uint32_t when)
{
    if (!when || !epochNow || when > epochNow + 60) {
        snprintf(buf, len, "--");
        return;
    }
    uint32_t d = epochNow - when;
    if (d < 120)
        snprintf(buf, len, "ora");
    else if (d < 3600)
        snprintf(buf, len, "%um", (unsigned)(d / 60));
    else if (d < 86400)
        snprintf(buf, len, "%uh", (unsigned)(d / 3600));
    else
        snprintf(buf, len, "%ug", (unsigned)(d / 86400));
}

static void fmtClock(char *buf, size_t len, uint32_t epochTime)
{
    if (epochTime < 1600000000u) {
        snprintf(buf, len, "--:--");
        return;
    }
    time_t t = epochTime;
    struct tm tmv;
    localtime_r(&t, &tmv);
    snprintf(buf, len, "%02d:%02d", tmv.tm_hour, tmv.tm_min);
}

static void fmtSnr(char *buf, size_t len, float snr, bool withUnit)
{
    if (std::isnan(snr))
        snprintf(buf, len, "--");
    else
        snprintf(buf, len, withUnit ? "%+.1f dB" : "%+.1f", (double)snr);
}

static lv_color_t snrColor(float snr)
{
    if (std::isnan(snr))
        return col::muted();
    if (snr >= 0)
        return col::emerald();
    if (snr >= -7)
        return col::amber();
    return col::red();
}

/** set a label's text only if it differs: an unchanged lv_label_set_text still re-lays out and redraws */
static bool setText(lv_obj_t *l, const char *t)
{
    if (!l || strcmp(lv_label_get_text(l), t) == 0)
        return false;
    lv_label_set_text(l, t);
    return true;
}

static void setTextColor(lv_obj_t *o, lv_color_t c)
{
    if (!lv_color_eq(lv_obj_get_style_text_color(o, LV_PART_MAIN), c))
        lv_obj_set_style_text_color(o, c, 0);
}

static void noPad(lv_obj_t *o)
{
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(o, 0, 0);
    lv_obj_set_scrollable(o, false);
}

// ============================================================================ singleton
MtDarkUI &MtDarkUI::instance()
{
    static MtDarkUI ui;
    return ui;
}

void MtDarkUI::initStyles()
{
    if (stylesReady)
        return;
    lv_style_init(&stCard);
    lv_style_set_bg_color(&stCard, col::card());
    lv_style_set_bg_opa(&stCard, LV_OPA_COVER);
    lv_style_set_border_color(&stCard, col::border());
    lv_style_set_border_width(&stCard, 1);
    lv_style_set_radius(&stCard, 7);
    lv_style_set_pad_all(&stCard, 6);
    lv_style_set_shadow_width(&stCard, 0);

    lv_style_init(&stBar);
    lv_style_set_bg_color(&stBar, col::bar());
    lv_style_set_bg_opa(&stBar, LV_OPA_COVER);
    lv_style_set_border_color(&stBar, col::border());
    lv_style_set_border_width(&stBar, 1);
    lv_style_set_radius(&stBar, 0);
    lv_style_set_pad_all(&stBar, 0);

    // visible focus ring for keyboard / trackball navigation
    lv_style_init(&stFocus);
    lv_style_set_outline_color(&stFocus, col::emerald());
    lv_style_set_outline_width(&stFocus, 1);
    lv_style_set_outline_pad(&stFocus, 1);
    lv_style_set_outline_opa(&stFocus, LV_OPA_COVER);
    stylesReady = true;
}

lv_obj_t *MtDarkUI::makeCard(lv_obj_t *parent, int32_t w, int32_t h)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_add_style(c, &stCard, 0);
    lv_obj_set_size(c, w, h);
    lv_obj_set_scrollable(c, false);
    return c;
}

lv_obj_t *MtDarkUI::makeLabel(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *txt)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_label_set_text(l, txt);
    return l;
}

lv_obj_t *MtDarkUI::makeButton(lv_obj_t *parent, int32_t w, int32_t h, const char *txt, lv_color_t fg, lv_color_t bg,
                               lv_color_t border)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_bg_color(b, bg, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(b, border, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_radius(b, 7, 0);
    lv_obj_set_style_bg_color(b, col::cardActive(), LV_STATE_PRESSED);
    lv_obj_add_style(b, &stFocus, LV_STATE_FOCUS_KEY);
    lv_obj_t *l = makeLabel(b, F12, fg, txt);
    lv_obj_center(l);
    return b;
}

void MtDarkUI::focusable(lv_obj_t *obj, Tab tab)
{
    lv_obj_add_style(obj, &stFocus, LV_STATE_FOCUS_KEY);
    lv_obj_add_event_cb(obj, onKey, LV_EVENT_KEY, this);
    tabFocus[tab].push_back(obj);
}

// ============================================================================ create
void MtDarkUI::create(lv_obj_t *screen, const Callbacks &callbacks)
{
    cb = callbacks;
    initStyles();

    group = lv_group_get_default();
    if (!group) {
        group = lv_group_create();
        lv_group_set_default(group);
    }
    // the input group must not swallow focus on the widgets we create below
    lv_group_remove_all_objs(group);

    root = screen ? screen : lv_screen_active();
    lv_obj_clean(root);
    lv_obj_set_style_bg_color(root, col::bg(), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(root, 0, 0);
    lv_obj_set_scrollable(root, false);

    buildStatusBar(root);

    lv_obj_t *viewport = lv_obj_create(root);
    noPad(viewport);
    lv_obj_set_size(viewport, W, VIEW_H);
    lv_obj_set_pos(viewport, 0, TOP_H);
    for (int i = 0; i < TabCount; i++) {
        views[i] = lv_obj_create(viewport);
        noPad(views[i]);
        lv_obj_set_size(views[i], W, VIEW_H);
        lv_obj_set_style_pad_all(views[i], PAD, 0);
        lv_obj_set_hidden(views[i], true);
    }

    buildDock(root);
    buildHome(views[TabHome]);
    buildChat(views[TabChat]);
    buildNodes(views[TabNodes]);
    buildRadar(views[TabRadar]);
    buildScan(views[TabScan]);
    buildSetup(views[TabSetup]);

    // objects created above were auto-added to the default group: start clean
    lv_group_remove_all_objs(group);
    current = TabCount; // force switch
    switchTab(TabHome);
}

// ============================================================================ status bar
void MtDarkUI::buildStatusBar(lv_obj_t *parent)
{
    lv_obj_t *bar = lv_obj_create(parent);
    lv_obj_remove_style_all(bar);
    lv_obj_add_style(bar, &stBar, 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_size(bar, W, TOP_H);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_scrollable(bar, false);

    lblOwner = makeLabel(bar, F14, col::emerald(), "----");
    lv_obj_align(lblOwner, LV_ALIGN_LEFT_MID, 7, 0);

    lv_obj_t *sep = makeLabel(bar, F14, col::border(), "|");
    lv_obj_align_to(sep, lblOwner, LV_ALIGN_OUT_RIGHT_MID, 5, 0);
    lv_obj_set_user_data(bar, sep);

    lblRegion = makeLabel(bar, F14, col::cyan(), "--");
    lv_obj_align_to(lblRegion, sep, LV_ALIGN_OUT_RIGHT_MID, 5, 0);

    // right side, laid out right-to-left
    battIcon = makeLabel(bar, F16, col::emerald(), LV_SYMBOL_BATTERY_FULL);
    lv_obj_align(battIcon, LV_ALIGN_RIGHT_MID, -6, 0);
    lblBatt = makeLabel(bar, F12, col::text(), "--%");
    lv_obj_align_to(lblBatt, battIcon, LV_ALIGN_OUT_LEFT_MID, -4, 0);

    pill = lv_obj_create(bar);
    lv_obj_remove_style_all(pill);
    lv_obj_set_size(pill, LV_SIZE_CONTENT, 17);
    lv_obj_set_style_pad_hor(pill, 6, 0);
    lv_obj_set_style_radius(pill, 4, 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(pill, col::slate(), 0);
    lv_obj_set_scrollable(pill, false);
    lblPill = makeLabel(pill, F12, col::text(), "IDLE");
    lv_obj_center(lblPill);
    lv_obj_align_to(pill, lblBatt, LV_ALIGN_OUT_LEFT_MID, -7, 0);

    lblGps = makeLabel(bar, F12, col::muted(), LV_SYMBOL_GPS " -");
    lv_obj_set_style_text_font(lblGps, F10, 0);
    lv_obj_align_to(lblGps, pill, LV_ALIGN_OUT_LEFT_MID, -7, 0);
}

static void relayoutStatusRight(lv_obj_t *battIcon, lv_obj_t *lblBatt, lv_obj_t *pill, lv_obj_t *lblGps)
{
    lv_obj_update_layout(lblBatt);
    lv_obj_align_to(lblBatt, battIcon, LV_ALIGN_OUT_LEFT_MID, -4, 0);
    lv_obj_update_layout(pill);
    lv_obj_align_to(pill, lblBatt, LV_ALIGN_OUT_LEFT_MID, -7, 0);
    lv_obj_align_to(lblGps, pill, LV_ALIGN_OUT_LEFT_MID, -7, 0);
}

void MtDarkUI::setOwner(const char *name)
{
    if (!lblOwner)
        return;
    lv_label_set_text(lblOwner, (name && *name) ? name : "----");
    lv_obj_t *bar = lv_obj_get_parent(lblOwner);
    lv_obj_t *sep = (lv_obj_t *)lv_obj_get_user_data(bar);
    lv_obj_update_layout(lblOwner);
    lv_obj_align_to(sep, lblOwner, LV_ALIGN_OUT_RIGHT_MID, 5, 0);
    lv_obj_align_to(lblRegion, sep, LV_ALIGN_OUT_RIGHT_MID, 5, 0);
}

void MtDarkUI::setRegion(const char *s)
{
    if (lblRegion)
        lv_label_set_text(lblRegion, s ? s : "--");
}

void MtDarkUI::setBattery(int percent, bool powered)
{
    if (!lblBatt)
        return;
    const char *icon = LV_SYMBOL_BATTERY_EMPTY;
    lv_color_t c = col::red();
    char txt[8];
    if (powered && percent > 100) {
        icon = LV_SYMBOL_CHARGE;
        c = col::emerald();
        snprintf(txt, sizeof(txt), "USB");
    } else {
        percent = std::clamp(percent, 0, 100);
        if (percent >= 80)
            icon = LV_SYMBOL_BATTERY_FULL;
        else if (percent >= 55)
            icon = LV_SYMBOL_BATTERY_3;
        else if (percent >= 30)
            icon = LV_SYMBOL_BATTERY_2;
        else if (percent >= 10)
            icon = LV_SYMBOL_BATTERY_1;
        c = percent >= 30 ? col::emerald() : (percent >= 10 ? col::amber() : col::red());
        snprintf(txt, sizeof(txt), "%d%%", percent);
    }
    setText(battIcon, icon);
    setTextColor(battIcon, c);
    if (setText(lblBatt, txt))
        relayoutStatusRight(battIcon, lblBatt, pill, lblGps);
}

void MtDarkUI::setGps(int sats, bool fix)
{
    if (!lblGps)
        return;
    char txt[16];
    if (sats < 0)
        snprintf(txt, sizeof(txt), LV_SYMBOL_GPS " -");
    else
        snprintf(txt, sizeof(txt), LV_SYMBOL_GPS " %d", sats);
    setTextColor(lblGps, fix ? col::emerald() : col::muted());
    if (setText(lblGps, txt))
        relayoutStatusRight(battIcon, lblBatt, pill, lblGps);
}

void MtDarkUI::setPill(const char *txt, lv_color_t fg, lv_color_t bg)
{
    if (!lblPill)
        return;
    if (strcmp(lv_label_get_text(lblPill), txt) != 0) {
        lv_label_set_text(lblPill, txt);
        relayoutStatusRight(battIcon, lblBatt, pill, lblGps);
    }
    setTextColor(lblPill, fg);
    if (!lv_color_eq(lv_obj_get_style_bg_color(pill, LV_PART_MAIN), bg))
        lv_obj_set_style_bg_color(pill, bg, 0);
}

void MtDarkUI::flashRadio(RadioState state)
{
    flashState = state;
    flashUntil = now + 1500;
    refreshPill();
}

void MtDarkUI::refreshPill()
{
    bool flashing = flashState != RadioState::Idle && (int32_t)(flashUntil - now) > 0;
    if (flashing && flashState == RadioState::Tx)
        setPill("TX", col::amber(), col::amberDim());
    else if (flashing && flashState == RadioState::Rx)
        setPill("RX", col::cyan(), col::cyanDim());
    else if (current == TabScan)
        setPill("SCAN", col::emerald(), col::emeraldDim());
    else
        setPill("IDLE", col::text(), col::slate());
}

// ============================================================================ dock
void MtDarkUI::buildDock(lv_obj_t *parent)
{
    lv_obj_t *dock = lv_obj_create(parent);
    lv_obj_remove_style_all(dock);
    lv_obj_add_style(dock, &stBar, 0);
    lv_obj_set_style_border_side(dock, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_size(dock, W, DOCK_H);
    lv_obj_set_pos(dock, 0, H - DOCK_H);
    lv_obj_set_scrollable(dock, false);

    static const char *icons[TabCount] = {LV_SYMBOL_HOME, LV_SYMBOL_ENVELOPE, LV_SYMBOL_LIST,
                                          LV_SYMBOL_GPS,  LV_SYMBOL_WIFI,     LV_SYMBOL_SETTINGS};
    static const char *names[TabCount] = {"HOME", "CHAT", "NODI", "RADAR", "SCAN", "SETUP"};
    const int32_t bw = W / TabCount; // 53
    for (int i = 0; i < TabCount; i++) {
        lv_obj_t *b = lv_button_create(dock);
        lv_obj_remove_style_all(b);
        lv_obj_set_size(b, (i == TabCount - 1) ? W - bw * (TabCount - 1) : bw, DOCK_H);
        lv_obj_set_pos(b, i * bw, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_color(b, col::emeraldDim(), 0);
        lv_obj_set_style_border_color(b, col::emerald(), 0);
        lv_obj_set_style_border_side(b, LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_width(b, 0, 0);
        lv_obj_add_style(b, &stFocus, LV_STATE_FOCUS_KEY);
        lv_obj_set_style_outline_pad(b, -2, LV_STATE_FOCUS_KEY);

        dockIcon[i] = makeLabel(b, F16, col::muted(), icons[i]);
        lv_obj_align(dockIcon[i], LV_ALIGN_TOP_MID, 0, 3);
        dockText[i] = makeLabel(b, F10, col::muted(), names[i]);
        lv_obj_align(dockText[i], LV_ALIGN_BOTTOM_MID, 0, -2);

        lv_obj_add_event_cb(b, onDockClicked, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        lv_obj_add_event_cb(b, onKey, LV_EVENT_KEY, this);
        dockBtn[i] = b;
    }
}

void MtDarkUI::onDockClicked(lv_event_t *e)
{
    auto idx = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    MtDarkUI::instance().switchTab((Tab)idx);
}

void MtDarkUI::switchTab(Tab tab)
{
    if (tab >= TabCount || tab == current)
        return;
    Tab prev = current;
    current = tab;

    if (prev == TabScan && cb.spectrumActive)
        cb.spectrumActive(false);
    if (tab == TabScan && cb.spectrumActive)
        cb.spectrumActive(true);

    for (int i = 0; i < TabCount; i++) {
        bool on = (i == tab);
        if (on)
            lv_obj_set_hidden(views[i], false);
        else
            lv_obj_set_hidden(views[i], true);
        lv_obj_set_style_bg_opa(dockBtn[i], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(dockBtn[i], on ? 2 : 0, 0);
        lv_obj_set_style_text_color(dockIcon[i], on ? col::emerald() : col::muted(), 0);
        lv_obj_set_style_text_color(dockText[i], on ? col::emerald() : col::muted(), 0);
    }

    if (tab == TabNodes)
        refreshNodesList();
    if (tab == TabRadar)
        refreshRadar();
    if (tab == TabScan)
        renderSpectrum();
    refreshPill();
    rebuildGroup();
    if (cb.tabChanged)
        cb.tabChanged(tab);
}

void MtDarkUI::rebuildGroup()
{
    if (!group)
        return;
    lv_group_remove_all_objs(group);
    if (dlg) { // modal dialog: only its controls take focus
        for (lv_obj_t *o : dlgFocus)
            lv_group_add_obj(group, o);
        lv_group_set_editing(group, false);
        return;
    }
    for (int i = 0; i < TabCount; i++)
        lv_group_add_obj(group, dockBtn[i]);
    for (lv_obj_t *o : tabFocus[current])
        if (!lv_obj_is_hidden(o))
            lv_group_add_obj(group, o);
    if (current == TabNodes)
        for (size_t i = 0; i < visibleRows && i < nodeRows.size(); i++)
            lv_group_add_obj(group, nodeRows[i].row);

    if (current == TabChat && chatInput) {
        lv_group_focus_obj(chatInput);
        lv_group_set_editing(group, true);
    } else {
        lv_group_set_editing(group, false);
        lv_group_focus_obj(dockBtn[current]);
    }
}

void MtDarkUI::focusDock()
{
    if (!group)
        return;
    lv_group_set_editing(group, false);
    lv_group_focus_obj(dockBtn[current]);
}

/** Shared keyboard / trackball handler for every focusable object. */
void MtDarkUI::onKey(lv_event_t *e)
{
    MtDarkUI &ui = *(MtDarkUI *)lv_event_get_user_data(e);
    lv_obj_t *target = lv_event_get_target_obj(e);
    uint32_t key = lv_event_get_key(e);

    const bool isTextarea = lv_obj_check_type(target, &lv_textarea_class);
    const bool isSlider = lv_obj_check_type(target, &lv_slider_class);
    bool isDock = false;
    for (int i = 0; i < TabCount; i++)
        isDock |= (target == ui.dockBtn[i]);

    if (ui.dlg) {
        if (key == LV_KEY_ESC)
            ui.closeDialog();
        return; // no tab hotkeys while a dialog is open; text fields get their characters as usual
    }

    if (key == LV_KEY_ESC) {
        ui.focusDock();
        return;
    }

    if (isTextarea) {
        // trackball left on an empty input = leave the text field
        if ((key == LV_KEY_DOWN || key == LV_KEY_LEFT) && lv_textarea_get_text(target)[0] == '\0')
            ui.focusDock();
        return; // all other keys are text input
    }

    if (isDock) {
        // trackball left/right arrive as KEY_DOWN/KEY_UP (see EncoderInputDriver type 3)
        if (key == LV_KEY_DOWN || key == LV_KEY_LEFT) {
            ui.switchTab((Tab)((ui.current + TabCount - 1) % TabCount));
            return;
        }
        if (key == LV_KEY_UP || key == LV_KEY_RIGHT) {
            ui.switchTab((Tab)((ui.current + 1) % TabCount));
            return;
        }
    }

    if (isSlider)
        return; // slider consumes left/right itself

    switch (key) {
    case 'h': case 'H': case '1': ui.switchTab(TabHome); break;
    case 'c': case 'C': case '2': ui.switchTab(TabChat); break;
    case 'n': case 'N': case '3': ui.switchTab(TabNodes); break;
    case 'r': case 'R': case '4': ui.switchTab(TabRadar); break;
    case 's': case 'S': case '5': ui.switchTab(TabScan); break;
    case 'i': case 'I': case '6': ui.switchTab(TabSetup); break;
    case 'p': case 'P':
        if (ui.current == TabScan)
            ui.resetPeak();
        break;
    case 'w': case 'W':
        if (ui.current == TabScan)
            lv_obj_send_event(ui.btnWf, LV_EVENT_CLICKED, nullptr);
        break;
    default:
        break;
    }
}

// ============================================================================ HOME
void MtDarkUI::buildHome(lv_obj_t *p)
{
    const int32_t gap = 5, kpiW = (IN_W - 2 * gap) / 3, kpiH = 46;
    const char *titles[3] = {"NODI ATTIVI", "ULTIMO SNR", "CH. UTIL"};
    const char *units[3] = {"", "dB", "%"};
    lv_obj_t **vals[3] = {&lblNodes, &lblSnr, &lblChUtil};
    lv_color_t colors[3] = {col::text(), col::emerald(), col::cyan()};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *c = makeCard(p, kpiW, kpiH);
        lv_obj_set_pos(c, i * (kpiW + gap), 0);
        lv_obj_t *t = makeLabel(c, F10, col::muted(), titles[i]);
        lv_obj_align(t, LV_ALIGN_TOP_LEFT, 0, -1);
        *vals[i] = makeLabel(c, F20, colors[i], "--");
        lv_obj_align(*vals[i], LV_ALIGN_BOTTOM_LEFT, 0, 3);
        if (i == 0) {
            lblNodesSub = makeLabel(c, F10, col::emerald(), "");
            lv_obj_align(lblNodesSub, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
        } else {
            lv_obj_t *u = makeLabel(c, F10, col::muted(), units[i]);
            lv_obj_align(u, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
        }
    }

    // last message card (clickable -> chat)
    lv_obj_t *mc = lv_button_create(p);
    lv_obj_remove_style_all(mc);
    lv_obj_add_style(mc, &stCard, 0);
    lv_obj_set_style_bg_color(mc, col::cardActive(), LV_STATE_PRESSED);
    lv_obj_set_size(mc, IN_W, 74);
    lv_obj_set_pos(mc, 0, kpiH + gap);
    lv_obj_set_scrollable(mc, false);
    focusable(mc, TabHome);
    lv_obj_add_event_cb(
        mc, [](lv_event_t *) { MtDarkUI::instance().switchTab(TabChat); }, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *badge = lv_obj_create(mc);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, LV_SIZE_CONTENT, 15);
    lv_obj_set_style_pad_hor(badge, 5, 0);
    lv_obj_set_style_radius(badge, 3, 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(badge, col::emeraldDim(), 0);
    lv_obj_align(badge, LV_ALIGN_TOP_LEFT, 0, 0);
    lblLastCh = makeLabel(badge, F10, col::emerald(), "PRIMARY CH");
    lv_obj_center(lblLastCh);

    lblLastFrom = makeLabel(mc, F14, col::emerald(), "Nessun messaggio");
    lv_obj_align_to(lblLastFrom, badge, LV_ALIGN_OUT_RIGHT_MID, 7, 0);
    lv_obj_set_user_data(mc, badge);

    lblLastMeta = makeLabel(mc, F10, col::muted(), "");
    lv_obj_align(lblLastMeta, LV_ALIGN_TOP_RIGHT, 0, 1);

    lblLastText = makeLabel(mc, F12, col::text(), "I messaggi ricevuti appariranno qui.");
    lv_obj_set_width(lblLastText, IN_W - 14);
    lv_obj_set_height(lblLastText, 30);
    lv_label_set_long_mode(lblLastText, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(lblLastText, LV_ALIGN_TOP_LEFT, 0, 19);

    lv_obj_t *hint = makeLabel(mc, F10, col::muted(), "Premi per aprire Chat / Rispondi");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_LEFT, 0, 1);
    lv_obj_t *arrow = makeLabel(mc, F10, col::emerald(), LV_SYMBOL_RIGHT);
    lv_obj_align(arrow, LV_ALIGN_BOTTOM_RIGHT, 0, 1);

    // quick actions
    const int32_t by = kpiH + gap + 74 + gap, bh = VIEW_H - 2 * PAD - by, bw = (IN_W - gap) / 2;
    // icon (built-in font, has LV_SYMBOL glyphs) + text (device-ui font, has accents) side by side
    auto iconize = [](lv_obj_t *btn, const char *icon) {
        lv_obj_t *txt = lv_obj_get_child(btn, 0);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(btn, 7, 0);
        lv_obj_t *ic = lv_label_create(btn);
        lv_obj_set_style_text_font(ic, F16, 0);
        lv_obj_set_style_text_color(ic, lv_obj_get_style_text_color(txt, LV_PART_MAIN), 0);
        lv_label_set_text(ic, icon);
        lv_obj_move_to_index(ic, 0);
    };
    lv_obj_t *bPos = makeButton(p, bw, bh, "INVIA POSIZIONE", col::emerald(), col::emeraldDim(), col::emerald());
    iconize(bPos, LV_SYMBOL_GPS);
    lv_obj_set_pos(bPos, 0, by);
    focusable(bPos, TabHome);
    lv_obj_add_event_cb(
        bPos,
        [](lv_event_t *) {
            MtDarkUI &ui = MtDarkUI::instance();
            if (ui.cb.sendPosition)
                ui.cb.sendPosition();
            ui.flashRadio(RadioState::Tx);
        },
        LV_EVENT_CLICKED, nullptr);

    lv_obj_t *bScan = makeButton(p, bw, bh, "SPETTRO 868", col::cyan(), col::card(), col::border());
    iconize(bScan, LV_SYMBOL_WIFI);
    lv_obj_set_pos(bScan, bw + gap, by);
    focusable(bScan, TabHome);
    lv_obj_add_event_cb(
        bScan, [](lv_event_t *) { MtDarkUI::instance().switchTab(TabScan); }, LV_EVENT_CLICKED, nullptr);
}

void MtDarkUI::setChannelUtil(float percent)
{
    if (!lblChUtil)
        return;
    char b[16];
    snprintf(b, sizeof(b), "%.1f", (double)percent);
    setText(lblChUtil, b);
    setTextColor(lblChUtil, percent < 25 ? col::cyan() : (percent < 40 ? col::amber() : col::red()));
}

void MtDarkUI::setLastSnr(float snr)
{
    if (!lblSnr)
        return;
    char b[16];
    fmtSnr(b, sizeof(b), snr, false);
    setText(lblSnr, b);
    setTextColor(lblSnr, snrColor(snr));
}

void MtDarkUI::updateHomeNodes()
{
    if (!lblNodes)
        return;
    unsigned online = 0, total = 0;
    for (auto &kv : nodes) {
        if (kv.first == ownNode)
            continue;
        total++;
        if (epoch && kv.second.lastHeard && epoch - kv.second.lastHeard < 2 * 3600)
            online++;
    }
    char b[16];
    snprintf(b, sizeof(b), "%u", online);
    setText(lblNodes, b);
    snprintf(b, sizeof(b), "/ %u", total);
    setText(lblNodesSub, b);
}

// ============================================================================ CHAT
void MtDarkUI::buildChat(lv_obj_t *p)
{
    chipRow = lv_obj_create(p);
    noPad(chipRow);
    lv_obj_set_size(chipRow, IN_W - 56, 22);
    lv_obj_set_pos(chipRow, 0, 0);
    lv_obj_set_flex_flow(chipRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(chipRow, 5, 0);
    lv_obj_set_scrollable(chipRow, true);
    lv_obj_set_scroll_dir(chipRow, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(chipRow, LV_SCROLLBAR_MODE_OFF);

    lblCrypto = makeLabel(p, F10, col::muted(), "");
    lv_obj_align(lblCrypto, LV_ALIGN_TOP_RIGHT, 0, 5);

    chatArea = lv_obj_create(p);
    noPad(chatArea);
    lv_obj_set_size(chatArea, IN_W, VIEW_H - 2 * PAD - 22 - 4 - 30 - 4);
    lv_obj_set_pos(chatArea, 0, 26);

    lv_obj_t *inRow = makeCard(p, IN_W, 30);
    lv_obj_set_style_pad_all(inRow, 0, 0);
    lv_obj_set_style_radius(inRow, 6, 0);
    lv_obj_align(inRow, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_t *prompt = makeLabel(inRow, F14, col::emerald(), ">");
    lv_obj_align(prompt, LV_ALIGN_LEFT_MID, 7, 0);

    chatInput = lv_textarea_create(inRow);
    lv_obj_remove_style_all(chatInput);
    lv_obj_set_size(chatInput, IN_W - 22 - 52, 28);
    lv_obj_align(chatInput, LV_ALIGN_LEFT_MID, 20, 0);
    lv_textarea_set_one_line(chatInput, true);
    lv_textarea_set_max_length(chatInput, 200);
    lv_textarea_set_placeholder_text(chatInput, "Scrivi con tastiera T-Deck...");
    lv_obj_set_style_text_font(chatInput, F12, 0);
    lv_obj_set_style_text_color(chatInput, col::text(), 0);
    lv_obj_set_style_text_color(chatInput, col::muted(), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_pad_top(chatInput, 7, 0);
    lv_obj_set_style_border_color(chatInput, col::emerald(), LV_PART_CURSOR);
    lv_obj_set_style_border_width(chatInput, 1, LV_PART_CURSOR);
    lv_obj_set_style_border_side(chatInput, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR);
    lv_obj_set_style_bg_opa(chatInput, LV_OPA_TRANSP, LV_PART_CURSOR);
    focusable(chatInput, TabChat);
    lv_obj_add_event_cb(
        chatInput, [](lv_event_t *) { MtDarkUI::instance().sendFromInput(); }, LV_EVENT_READY, nullptr);

    btnTx = makeButton(inRow, 44, 22, "TX", col::bg(), col::emerald(), col::emerald());
    lv_obj_set_style_radius(btnTx, 5, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(btnTx, 0), F14, 0);
    lv_obj_align(btnTx, LV_ALIGN_RIGHT_MID, -4, 0);
    focusable(btnTx, TabChat);
    lv_obj_add_event_cb(
        btnTx, [](lv_event_t *) { MtDarkUI::instance().sendFromInput(); }, LV_EVENT_CLICKED, nullptr);

    setChannel(0, "LongFast", "");
}

static lv_obj_t *makeChip(lv_obj_t *row, const char *txt, lv_style_t *focusStyle)
{
    lv_obj_t *chip = lv_button_create(row);
    lv_obj_remove_style_all(chip);
    lv_obj_set_size(chip, LV_SIZE_CONTENT, 22);
    lv_obj_set_style_pad_hor(chip, 8, 0);
    lv_obj_set_style_radius(chip, 5, 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(chip, col::card(), 0);
    lv_obj_set_style_border_width(chip, 1, 0);
    lv_obj_set_style_border_color(chip, col::border(), 0);
    lv_obj_add_style(chip, focusStyle, LV_STATE_FOCUS_KEY);
    lv_obj_t *l = lv_label_create(chip);
    lv_obj_set_style_text_font(l, F12, 0);
    lv_obj_set_style_text_color(l, col::muted(), 0);
    lv_label_set_text(l, txt);
    lv_obj_center(l);
    return chip;
}

void MtDarkUI::ensureChip(uint32_t conv)
{
    Conversation &c = convs[conv];
    char txt[48];
    if (conv < 8)
        snprintf(txt, sizeof(txt), "#%s", c.name.empty() ? "canale" : c.name.c_str());
    else
        snprintf(txt, sizeof(txt), "@%s", c.name.empty() ? "DM" : c.name.c_str());
    if (!c.chip) {
        c.chip = makeChip(chipRow, txt, &stFocus);
        lv_obj_set_user_data(c.chip, (void *)(uintptr_t)conv);
        lv_obj_add_event_cb(
            c.chip,
            [](lv_event_t *e) {
                auto conv = (uint32_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
                MtDarkUI::instance().selectConversation(conv);
            },
            LV_EVENT_CLICKED, nullptr);
        focusable(c.chip, TabChat);
        if (current == TabChat)
            rebuildGroup();
    } else {
        lv_label_set_text(lv_obj_get_child(c.chip, 0), txt);
    }
    if (!c.list) {
        c.list = lv_obj_create(chatArea);
        noPad(c.list);
        lv_obj_set_size(c.list, IN_W, lv_obj_get_style_height(chatArea, LV_PART_MAIN));
        lv_obj_set_scrollable(c.list, true);
        lv_obj_set_scroll_dir(c.list, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(c.list, LV_SCROLLBAR_MODE_ACTIVE);
        lv_obj_set_flex_flow(c.list, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(c.list, 5, 0);
        lv_obj_set_hidden(c.list, true);
    }
    if (convs.size() == 1)
        selectConversation(conv);
}

lv_obj_t *MtDarkUI::conversationList(uint32_t conv)
{
    ensureChip(conv);
    return convs[conv].list;
}

void MtDarkUI::setChannel(uint8_t idx, const char *name, const char *crypto)
{
    Conversation &c = convs[idx];
    c.name = name ? name : "";
    c.crypto = crypto ? crypto : "";
    ensureChip(idx);
    if (activeConv == idx)
        lv_label_set_text(lblCrypto, c.crypto.c_str());
}

void MtDarkUI::setDirectName(uint32_t node, const char *shortName)
{
    Conversation &c = convs[node];
    if (shortName && *shortName && c.name != shortName) {
        c.name = shortName;
        if (c.chip)
            ensureChip(node); // relabel
    }
    ensureChip(node);
}

void MtDarkUI::selectConversation(uint32_t conv)
{
    activeConv = conv;
    for (auto &kv : convs) {
        bool on = kv.first == conv;
        if (kv.second.list) {
            if (on)
                lv_obj_set_hidden(kv.second.list, false);
            else
                lv_obj_set_hidden(kv.second.list, true);
        }
        if (kv.second.chip) {
            lv_obj_set_style_bg_color(kv.second.chip, on ? col::emerald() : col::card(), 0);
            lv_obj_set_style_border_color(kv.second.chip, on ? col::emerald() : col::border(), 0);
            lv_obj_set_style_text_color(lv_obj_get_child(kv.second.chip, 0), on ? col::bg() : col::muted(), 0);
        }
    }
    Conversation &c = convs[conv];
    lv_label_set_text(lblCrypto, conv < 8 ? c.crypto.c_str() : "PKI");
    if (c.list)
        lv_obj_scroll_to_y(c.list, LV_COORD_MAX, LV_ANIM_OFF);
}

uint32_t MtDarkUI::addMessage(uint32_t conv, const char *from, const char *text, uint32_t when, bool mine, bool restoring)
{
    lv_obj_t *list = conversationList(conv);
    Conversation &c = convs[conv];

    // keep RAM bounded
    while (c.count >= MAX_MSGS_PER_CONV && lv_obj_get_child_count(list) > 0) {
        lv_obj_delete(lv_obj_get_child(list, 0));
        c.count--;
    }

    lv_obj_t *wrap = lv_obj_create(list);
    noPad(wrap);
    lv_obj_set_size(wrap, lv_pct(100), LV_SIZE_CONTENT);

    lv_obj_t *b = lv_obj_create(wrap);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(b, 262, 0);
    lv_obj_set_style_pad_hor(b, 8, 0);
    lv_obj_set_style_pad_ver(b, 5, 0);
    lv_obj_set_style_radius(b, 7, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, mine ? col::emeraldDim() : col::card(), 0);
    lv_obj_set_style_border_color(b, mine ? col::emerald() : col::border(), 0);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(b, 2, 0);
    lv_obj_set_scrollable(b, false);
    lv_obj_align(b, mine ? LV_ALIGN_TOP_RIGHT : LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *head = lv_obj_create(b);
    noPad(head);
    lv_obj_set_size(head, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(head, 6, 0);
    makeLabel(head, F10, mine ? col::emerald() : col::cyan(), from ? from : "?");
    char clk[8];
    fmtClock(clk, sizeof(clk), when);
    makeLabel(head, F10, col::muted(), clk);
    uint32_t id = 0;
    if (mine) {
        lv_obj_t *st = makeLabel(head, F10, col::muted(), LV_SYMBOL_REFRESH);
        id = nextMsgId++;
        msgStatus[id] = st;
    }

    lv_obj_t *body = makeLabel(b, F12, col::text(), text ? text : "");
    lv_label_set_long_mode(body, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_max_width(body, 246, 0);
    lv_obj_set_width(body, LV_SIZE_CONTENT);

    c.count++;
    lv_obj_scroll_to_y(list, LV_COORD_MAX, LV_ANIM_OFF);

    if (!mine) {
        // home card: last received message
        lastMsgEpoch = when;
        lv_label_set_text(lblLastFrom, from ? from : "?");
        lv_obj_t *badge = (lv_obj_t *)lv_obj_get_user_data(lv_obj_get_parent(lblLastFrom));
        if (conv < 8)
            lv_label_set_text(lblLastCh, conv == 0 ? "PRIMARY CH" : (std::string("CH ") + std::to_string(conv)).c_str());
        else
            lv_label_set_text(lblLastCh, "DIRETTO");
        lv_obj_update_layout(badge);
        lv_obj_align_to(lblLastFrom, badge, LV_ALIGN_OUT_RIGHT_MID, 7, 0);
        char q[240];
        snprintf(q, sizeof(q), "\"%s\"", text ? text : "");
        lv_label_set_text(lblLastText, q);
        if (!restoring)
            flashRadio(RadioState::Rx);
    }
    return id;
}

void MtDarkUI::setMessageStatus(uint32_t id, int status)
{
    auto it = msgStatus.find(id);
    if (it == msgStatus.end())
        return;
    if (status == 1) {
        lv_label_set_text(it->second, LV_SYMBOL_OK);
        lv_obj_set_style_text_color(it->second, col::emerald(), 0);
    } else if (status == 2) {
        lv_label_set_text(it->second, LV_SYMBOL_CLOSE);
        lv_obj_set_style_text_color(it->second, col::red(), 0);
    }
    if (status != 0)
        msgStatus.erase(it);
}

void MtDarkUI::sendFromInput()
{
    const char *txt = lv_textarea_get_text(chatInput);
    if (!txt || !*txt)
        return;
    std::string msg = txt;
    lv_textarea_set_text(chatInput, "");
    if (cb.sendText)
        cb.sendText(activeConv, msg.c_str()); // adapter adds the bubble (needs request id)
    flashRadio(RadioState::Tx);
}

// ============================================================================ NODES
void MtDarkUI::buildNodes(lv_obj_t *p)
{
    lv_obj_t *h1 = makeLabel(p, F10, col::muted(), "NODO / RUOLO");
    lv_obj_set_pos(h1, 2, 0);
    lv_obj_t *h2 = makeLabel(p, F10, col::muted(), "DIST • SNR • BATT");
    lv_obj_align(h2, LV_ALIGN_TOP_RIGHT, -2, 0);

    nodeList = lv_obj_create(p);
    noPad(nodeList);
    lv_obj_set_size(nodeList, IN_W, VIEW_H - 2 * PAD - 16);
    lv_obj_set_pos(nodeList, 0, 16);
    lv_obj_set_scrollable(nodeList, true);
    lv_obj_set_scroll_dir(nodeList, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(nodeList, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_flex_flow(nodeList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(nodeList, 5, 0);
}

void MtDarkUI::setOwnNode(uint32_t num) { ownNode = num; }

void MtDarkUI::upsertNode(const NodeView &n)
{
    NodeView &dst = nodes[n.num];
    dst = n;
    nodesDirty = true;
    if (n.num == ownNode && n.hasPos)
        setOwnPosition(n.lat, n.lon, true);
}

void MtDarkUI::removeNode(uint32_t num)
{
    nodes.erase(num);
    nodesDirty = true;
}

void MtDarkUI::setOwnPosition(double lat, double lon, bool valid)
{
    ownLat = lat;
    ownLon = lon;
    ownPosValid = valid && !(lat == 0 && lon == 0);
    nodesDirty = true;
}

// One reusable row per visible node: created once, then only its texts/colours change.
// Rebuilding ~300 LVGL objects every refresh cost 100-200 ms on the ESP32-S3.
void MtDarkUI::fillNodeRow(NodeRow &r, const NodeView &n)
{
    r.num = n.num;
    lv_obj_set_user_data(r.row, (void *)(uintptr_t)n.num);

    const char *name = !n.longName.empty() ? n.longName.c_str() : (!n.shortName.empty() ? n.shortName.c_str() : "?");
    const bool nameChanged = setText(r.name, name);

    const bool hasRole = !n.role.empty();
    const int8_t infra =
        !hasRole ? -1 : (n.role.find("ROUTER") != std::string::npos || n.role.find("REPEATER") != std::string::npos ? 1 : 0);
    if (infra != r.infra) {
        r.infra = infra;
        lv_obj_set_hidden(r.badge, infra < 0);
        if (infra >= 0) {
            lv_obj_set_style_border_color(r.badge, infra ? col::cyan() : col::muted(), 0);
            lv_obj_set_style_bg_color(r.badge, infra ? col::cyanDim() : col::slate(), 0);
            lv_obj_set_style_text_color(r.badgeLbl, infra ? col::cyan() : col::muted(), 0);
        }
    }
    const bool roleChanged = hasRole && setText(r.badgeLbl, n.role.c_str());
    if (hasRole && (nameChanged || roleChanged || r.badgeUnplaced)) {
        lv_obj_update_layout(r.row);
        lv_obj_align_to(r.badge, r.name, LV_ALIGN_OUT_RIGHT_MID, 6, 0);
        r.badgeUnplaced = false;
    }

    char ago[12], hops[12], buf[64];
    fmtAgo(ago, sizeof(ago), epoch, n.lastHeard);
    if (n.hops == 0xFF)
        snprintf(hops, sizeof(hops), "? hop");
    else
        snprintf(hops, sizeof(hops), "%u hop", n.hops);
    snprintf(buf, sizeof(buf), "!%08x • %s • %s", (unsigned)n.num, hops, ago);
    setText(r.sub, buf);

    fmtSnr(buf, sizeof(buf), n.snr, true);
    setText(r.snr, buf);
    const uint32_t sc = lv_color_to_u32(snrColor(n.snr));
    if (sc != r.snrColor) {
        r.snrColor = sc;
        lv_obj_set_style_text_color(r.snr, snrColor(n.snr), 0);
    }

    char dist[20] = "-- km", batt[12] = "--";
    if (ownPosValid && n.hasPos) {
        double km = haversineKm(ownLat, ownLon, n.lat, n.lon);
        snprintf(dist, sizeof(dist), km < 10 ? "%.2f km" : "%.1f km", km);
    }
    if (n.battery > 100)
        snprintf(batt, sizeof(batt), "USB");
    else if (n.battery >= 0)
        snprintf(batt, sizeof(batt), "%d%%", n.battery);
    snprintf(buf, sizeof(buf), "%s • %s", dist, batt);
    setText(r.right, buf);
}

MtDarkUI::NodeRow &MtDarkUI::makeNodeRow()
{
    NodeRow r;
    r.row = lv_button_create(nodeList);
    lv_obj_remove_style_all(r.row);
    lv_obj_add_style(r.row, &stCard, 0);
    lv_obj_add_style(r.row, &stFocus, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_bg_color(r.row, col::cardActive(), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_pad_hor(r.row, 8, 0);
    lv_obj_set_style_pad_ver(r.row, 5, 0);
    lv_obj_set_size(r.row, IN_W - 4, 42);
    lv_obj_set_scrollable(r.row, false);
    lv_obj_add_event_cb(r.row, onKey, LV_EVENT_KEY, this);
    lv_obj_add_event_cb(
        r.row,
        [](lv_event_t *e) {
            MtDarkUI &ui = MtDarkUI::instance();
            ui.radarSel = (uint32_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
            ui.switchTab(TabRadar);
        },
        LV_EVENT_CLICKED, nullptr);

    r.name = makeLabel(r.row, F14, col::text(), "");
    lv_label_set_long_mode(r.name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_max_width(r.name, 150, 0);
    lv_obj_set_width(r.name, LV_SIZE_CONTENT);
    lv_obj_align(r.name, LV_ALIGN_TOP_LEFT, 0, -2);

    r.badge = lv_obj_create(r.row);
    lv_obj_remove_style_all(r.badge);
    lv_obj_set_size(r.badge, LV_SIZE_CONTENT, 14);
    lv_obj_set_style_pad_hor(r.badge, 4, 0);
    lv_obj_set_style_radius(r.badge, 3, 0);
    lv_obj_set_style_border_width(r.badge, 1, 0);
    lv_obj_set_style_bg_opa(r.badge, LV_OPA_COVER, 0);
    lv_obj_set_hidden(r.badge, true);
    r.badgeLbl = makeLabel(r.badge, F10, col::muted(), "");
    lv_obj_center(r.badgeLbl);

    r.sub = makeLabel(r.row, F10, col::muted(), "");
    lv_obj_align(r.sub, LV_ALIGN_BOTTOM_LEFT, 0, 1);
    r.snr = makeLabel(r.row, F14, col::muted(), "");
    lv_obj_align(r.snr, LV_ALIGN_TOP_RIGHT, 0, -2);
    r.right = makeLabel(r.row, F10, col::muted(), "");
    lv_obj_align(r.right, LV_ALIGN_BOTTOM_RIGHT, 0, 1);

    nodeRows.push_back(r);
    return nodeRows.back();
}

void MtDarkUI::refreshNodesList()
{
    nodesDirty = false;
    nodesRefreshedAt = now;
    updateHomeNodes();
    if (!nodeList)
        return;

    // order: most recently heard first - but while the user is moving through the list keep the
    // current order, so the row under the cursor does not change identity
    lv_obj_t *f = group ? lv_group_get_focused(group) : nullptr;
    const bool browsing = f && lv_obj_get_parent(f) == nodeList;
    std::vector<uint32_t> order;
    if (browsing) {
        for (uint32_t num : rowOrder)
            if (nodes.count(num))
                order.push_back(num);
        for (auto &kv : nodes)
            if (kv.first != ownNode && std::find(order.begin(), order.end(), kv.first) == order.end())
                order.push_back(kv.first);
    } else {
        for (auto &kv : nodes)
            if (kv.first != ownNode)
                order.push_back(kv.first);
        std::sort(order.begin(), order.end(),
                  [this](uint32_t a, uint32_t b) { return nodes[a].lastHeard > nodes[b].lastHeard; });
    }
    if (order.size() > (size_t)MAX_NODE_ROWS)
        order.resize(MAX_NODE_ROWS);
    rowOrder = order;

    const size_t visibleBefore = visibleRows;
    while (nodeRows.size() < order.size())
        makeNodeRow();
    for (size_t i = 0; i < nodeRows.size(); i++) {
        const bool used = i < order.size();
        if (used)
            fillNodeRow(nodeRows[i], nodes[order[i]]);
        if (lv_obj_is_hidden(nodeRows[i].row) == used)
            lv_obj_set_hidden(nodeRows[i].row, !used);
    }
    visibleRows = order.size();

    if (!nodeEmpty) {
        nodeEmpty = makeLabel(nodeList, F12, col::muted(), "Nessun nodo ancora ricevuto.\nResta in ascolto qualche minuto.");
        lv_obj_set_style_pad_top(nodeEmpty, 30, 0);
        lv_obj_set_width(nodeEmpty, IN_W);
        lv_obj_set_style_text_align(nodeEmpty, LV_TEXT_ALIGN_CENTER, 0);
    }
    if (lv_obj_is_hidden(nodeEmpty) != !order.empty())
        lv_obj_set_hidden(nodeEmpty, !order.empty());

    // the input group only needs rebuilding when rows appear or disappear
    if (current == TabNodes && visibleRows != visibleBefore) {
        lv_obj_t *keep = browsing ? f : nullptr;
        rebuildGroup();
        if (keep && !lv_obj_is_hidden(keep))
            lv_group_focus_obj(keep);
    }
}

// ============================================================================ RADAR
void MtDarkUI::buildRadar(lv_obj_t *p)
{
    const int32_t D = VIEW_H - 2 * PAD; // 170
    radar = lv_obj_create(p);
    lv_obj_remove_style_all(radar);
    lv_obj_set_size(radar, D, D);
    lv_obj_set_pos(radar, 0, 0);
    lv_obj_set_style_radius(radar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(radar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(radar, col::card(), 0);
    lv_obj_set_style_border_width(radar, 1, 0);
    lv_obj_set_style_border_color(radar, col::border(), 0);
    lv_obj_set_scrollable(radar, false);

    // inner rings
    for (int r = 1; r <= 2; r++) {
        int32_t d = D * r / 3;
        lv_obj_t *ring = lv_obj_create(radar);
        lv_obj_remove_style_all(ring);
        lv_obj_set_size(ring, d, d);
        lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(ring, 1, 0);
        lv_obj_set_style_border_color(ring, col::border(), 0);
        lv_obj_center(ring);
    }
    // crosshair
    for (int i = 0; i < 2; i++) {
        lv_obj_t *ln = lv_obj_create(radar);
        lv_obj_remove_style_all(ln);
        lv_obj_set_style_bg_opa(ln, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(ln, col::border(), 0);
        lv_obj_set_size(ln, i ? 1 : D - 2, i ? D - 2 : 1);
        lv_obj_center(ln);
    }
    struct {
        const char *t;
        lv_align_t a;
        int x, y;
        bool green;
    } card[] = {{"N", LV_ALIGN_TOP_MID, 0, 5, true},
                {"S", LV_ALIGN_BOTTOM_MID, 0, -5, false},
                {"O", LV_ALIGN_LEFT_MID, 6, 0, false},
                {"E", LV_ALIGN_RIGHT_MID, -6, 0, false}};
    for (auto &c : card) {
        lv_obj_t *l = makeLabel(radar, F10, c.green ? col::emerald() : col::muted(), c.t);
        lv_obj_align(l, c.a, c.x, c.y);
    }
    radarRange = makeLabel(p, F10, col::muted(), "");
    lv_obj_set_pos(radarRange, 2, D - 12);

    for (int i = 0; i < MAX_RADAR_DOTS; i++) {
        lv_obj_t *d = lv_obj_create(radar);
        lv_obj_remove_style_all(d);
        lv_obj_set_size(d, 8, 8);
        lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(d, col::amber(), 0);
        lv_obj_set_hidden(d, true);
        radarDots.push_back(d);
    }
    lv_obj_t *me = lv_obj_create(radar);
    lv_obj_remove_style_all(me);
    lv_obj_set_size(me, 12, 12);
    lv_obj_set_style_radius(me, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(me, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(me, col::cyan(), 0);
    lv_obj_center(me);

    // target panel
    const int32_t cw = IN_W - D - 8;
    lv_obj_t *info = makeCard(p, cw, D);
    lv_obj_set_pos(info, D + 8, 0);
    lv_obj_set_style_pad_all(info, 8, 0);
    lv_obj_t *t = makeLabel(info, F10, col::muted(), "TARGET SELEZIONATO");
    lv_obj_set_pos(t, 0, 0);
    lblTgtName = makeLabel(info, F14, col::emerald(), "--");
    lv_label_set_long_mode(lblTgtName, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(lblTgtName, cw - 16);
    lv_obj_set_pos(lblTgtName, 0, 16);
    lblTgtRole = makeLabel(info, F10, col::muted(), "");
    lv_obj_set_pos(lblTgtRole, 0, 36);

    const char *rows[3] = {"Distanza:", "Azimut:", "Segnale:"};
    lv_obj_t **vals[3] = {&lblTgtDist, &lblTgtAz, &lblTgtSnr};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *k = makeLabel(info, F12, col::muted(), rows[i]);
        lv_obj_set_pos(k, 0, 56 + i * 19);
        *vals[i] = makeLabel(info, F12, i == 1 ? col::cyan() : col::text(), "--");
        lv_obj_align(*vals[i], LV_ALIGN_TOP_RIGHT, 0, 56 + i * 19);
    }
    lv_obj_t *bNext = makeButton(info, cw - 16, 24, "PROSSIMO NODO " LV_SYMBOL_LOOP, col::emerald(), col::emeraldDim(),
                                 col::emeraldDim());
    lv_obj_set_style_text_font(lv_obj_get_child(bNext, 0), F10, 0);
    lv_obj_align(bNext, LV_ALIGN_BOTTOM_MID, 0, 0);
    focusable(bNext, TabRadar);
    lv_obj_add_event_cb(
        bNext, [](lv_event_t *) { MtDarkUI::instance().selectRadarNode(+1); }, LV_EVENT_CLICKED, nullptr);
}

const NodeView *MtDarkUI::radarTarget() const
{
    auto it = nodes.find(radarSel);
    return it == nodes.end() ? nullptr : &it->second;
}

void MtDarkUI::selectRadarNode(int step)
{
    std::vector<uint32_t> ids;
    for (auto &kv : nodes)
        if (kv.first != ownNode && kv.second.hasPos)
            ids.push_back(kv.first);
    if (ids.empty())
        for (auto &kv : nodes)
            if (kv.first != ownNode)
                ids.push_back(kv.first);
    if (ids.empty())
        return;
    auto it = std::find(ids.begin(), ids.end(), radarSel);
    int idx = it == ids.end() ? 0 : (int)(it - ids.begin()) + step;
    idx = (idx % (int)ids.size() + (int)ids.size()) % (int)ids.size();
    radarSel = ids[idx];
    refreshRadar();
}

void MtDarkUI::refreshRadar()
{
    if (!radar)
        return;
    const int32_t D = lv_obj_get_width(radar), R = D / 2 - 10;

    if (!radarTarget()) {
        uint32_t best = 0, bestHeard = 0;
        bool bestPos = false;
        for (auto &kv : nodes) {
            const NodeView &n = kv.second;
            if (n.num == ownNode)
                continue;
            bool better = (n.hasPos && !bestPos) || (n.hasPos == bestPos && n.lastHeard >= bestHeard);
            if (!best || better) {
                best = n.num;
                bestHeard = n.lastHeard;
                bestPos = n.hasPos;
            }
        }
        radarSel = best;
    }
    const NodeView *tgt = radarTarget();

    // range: farthest positioned node, rounded up to a nice value
    double maxKm = 0;
    if (ownPosValid)
        for (auto &kv : nodes)
            if (kv.first != ownNode && kv.second.hasPos)
                maxKm = std::max(maxKm, haversineKm(ownLat, ownLon, kv.second.lat, kv.second.lon));
    static const double steps[] = {0.5, 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000};
    double range = 1000;
    for (double s : steps)
        if (maxKm <= s) {
            range = s;
            break;
        }
    if (ownPosValid)
        lv_label_set_text_fmt(radarRange, "R %s km", range < 1 ? "0.5" : std::to_string((int)range).c_str());
    else
        lv_label_set_text(radarRange, "nessun fix GPS");

    size_t used = 0;
    if (ownPosValid) {
        for (auto &kv : nodes) {
            if (used >= radarDots.size())
                break;
            const NodeView &n = kv.second;
            if (n.num == ownNode || !n.hasPos)
                continue;
            double km = haversineKm(ownLat, ownLon, n.lat, n.lon);
            double br = bearingDeg(ownLat, ownLon, n.lat, n.lon) * M_PI / 180.0;
            double rr = std::min(1.0, km / range) * R;
            int32_t x = (int32_t)(D / 2 + rr * sin(br)), y = (int32_t)(D / 2 - rr * cos(br));
            bool sel = tgt && n.num == tgt->num;
            lv_obj_t *d = radarDots[used++];
            int32_t sz = sel ? 14 : 8;
            lv_obj_set_size(d, sz, sz);
            lv_obj_set_pos(d, x - sz / 2, y - sz / 2);
            lv_obj_set_style_bg_color(d, sel ? col::emerald() : col::amber(), 0);
            lv_obj_set_style_border_width(d, sel ? 2 : 0, 0);
            lv_obj_set_style_border_color(d, col::emeraldDim(), 0);
            lv_obj_set_hidden(d, false);
            if (sel)
                lv_obj_move_foreground(d);
        }
    }
    for (size_t i = used; i < radarDots.size(); i++)
        lv_obj_set_hidden(radarDots[i], true);

    if (!tgt) {
        lv_label_set_text(lblTgtName, "--");
        lv_label_set_text(lblTgtRole, "nessun nodo");
        lv_label_set_text(lblTgtDist, "--");
        lv_label_set_text(lblTgtAz, "--");
        lv_label_set_text(lblTgtSnr, "--");
        return;
    }
    lv_label_set_text(lblTgtName, !tgt->longName.empty() ? tgt->longName.c_str() : tgt->shortName.c_str());
    char b[48];
    if (tgt->hops == 0xFF)
        snprintf(b, sizeof(b), "%s • ? HOP", tgt->role.c_str());
    else
        snprintf(b, sizeof(b), "%s • %u HOP", tgt->role.c_str(), tgt->hops);
    lv_label_set_text(lblTgtRole, b);
    if (ownPosValid && tgt->hasPos) {
        double km = haversineKm(ownLat, ownLon, tgt->lat, tgt->lon);
        double br = bearingDeg(ownLat, ownLon, tgt->lat, tgt->lon);
        snprintf(b, sizeof(b), km < 10 ? "%.2f km" : "%.1f km", km);
        lv_label_set_text(lblTgtDist, b);
        snprintf(b, sizeof(b), "%03d° %s", (int)lround(br) % 360, compass8(br));
        lv_label_set_text(lblTgtAz, b);
    } else {
        lv_label_set_text(lblTgtDist, tgt->hasPos ? "no GPS mio" : "no posiz.");
        lv_label_set_text(lblTgtAz, "--");
    }
    fmtSnr(b, sizeof(b), tgt->snr, true);
    lv_label_set_text(lblTgtSnr, b);
    lv_obj_set_style_text_color(lblTgtSnr, snrColor(tgt->snr), 0);
}

// ============================================================================ SCAN (spectrum)
void MtDarkUI::buildScan(lv_obj_t *p)
{
    lv_obj_t *hdr = makeCard(p, IN_W, 24);
    lv_obj_set_style_pad_hor(hdr, 7, 0);
    lv_obj_set_style_pad_ver(hdr, 0, 0);
    lv_obj_set_pos(hdr, 0, 0);
    lblNf = makeLabel(hdr, F12, col::emerald(), "863-870MHz  NF: --");
    lv_obj_align(lblNf, LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *bRst = makeButton(hdr, 50, 17, "RST PK", col::amber(), col::amberDim(), col::amber());
    lv_obj_set_style_radius(bRst, 4, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(bRst, 0), F10, 0);
    lv_obj_align(bRst, LV_ALIGN_RIGHT_MID, 0, 0);
    focusable(bRst, TabScan);
    lv_obj_add_event_cb(
        bRst, [](lv_event_t *) { MtDarkUI::instance().resetPeak(); }, LV_EVENT_CLICKED, nullptr);

    btnWf = makeButton(hdr, 46, 17, "WF:ON", col::cyan(), col::cyanDim(), col::cyan());
    lv_obj_set_style_radius(btnWf, 4, 0);
    lblWf = lv_obj_get_child(btnWf, 0);
    lv_obj_set_style_text_font(lblWf, F10, 0);
    lv_obj_align_to(btnWf, bRst, LV_ALIGN_OUT_LEFT_MID, -6, 0);
    focusable(btnWf, TabScan);
    lv_obj_add_event_cb(
        btnWf,
        [](lv_event_t *) {
            MtDarkUI &ui = MtDarkUI::instance();
            ui.waterfall = !ui.waterfall;
            lv_label_set_text(ui.lblWf, ui.waterfall ? "WF:ON" : "WF:OFF");
            ui.renderSpectrum();
        },
        LV_EVENT_CLICKED, nullptr);

    canvasW = IN_W;
    canvasH = VIEW_H - 2 * PAD - 24 - 3 - 2 - 13;
    canvasBuf = lv_draw_buf_create(canvasW, canvasH, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
    canvas = lv_canvas_create(p);
    lv_obj_set_pos(canvas, 0, 27);
    if (canvasBuf) {
        lv_canvas_set_draw_buf(canvas, canvasBuf);
        lv_canvas_fill_bg(canvas, col::plot(), LV_OPA_COVER);
    }
    lv_obj_set_style_border_width(canvas, 0, 0);

    // dB grid labels (drawn over the canvas)
    for (int db = -60; db >= -100; db -= 20) {
        lv_obj_t *l = makeLabel(p, F10, lv_color_hex(0x4B5563), std::to_string(db).c_str());
        gridLabels.push_back(l);
    }

    banner = lv_obj_create(p);
    lv_obj_remove_style_all(banner);
    lv_obj_set_size(banner, IN_W - 8, 18);
    lv_obj_set_pos(banner, 4, 31);
    lv_obj_set_style_radius(banner, 4, 0);
    lv_obj_set_style_bg_opa(banner, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(banner, col::redDim(), 0);
    lv_obj_set_style_border_width(banner, 1, 0);
    lv_obj_set_style_border_color(banner, col::red(), 0);
    lv_obj_set_scrollable(banner, false);
    lv_obj_t *bl = makeLabel(banner, F10, col::red(), LV_SYMBOL_WARNING " HIGH NOISE / SATURATION RISK");
    lv_obj_align(bl, LV_ALIGN_LEFT_MID, 6, 0);
    lv_obj_t *br = makeLabel(banner, F10, col::muted(), "LNA OVERLOAD");
    lv_obj_align(br, LV_ALIGN_RIGHT_MID, -6, 0);
    lv_obj_set_hidden(banner, true);

    lblWait = makeLabel(p, F12, col::muted(), "In attesa dello sweep...");
    lv_obj_set_width(lblWait, IN_W);
    lv_obj_set_style_text_align(lblWait, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lblWait, 0, 27 + canvasH / 2 - 8);

    const int32_t fy = VIEW_H - 2 * PAD - 12;
    lblFStart = makeLabel(p, F10, col::muted(), "863.0");
    lv_obj_set_pos(lblFStart, 0, fy);
    lblFMid = makeLabel(p, F10, col::emerald(), LV_SYMBOL_DOWN " CH: 869.525 MHz (LF)");
    lv_obj_align(lblFMid, LV_ALIGN_TOP_MID, 0, fy);
    lblFEnd = makeLabel(p, F10, col::muted(), "870.0");
    lv_obj_align(lblFEnd, LV_ALIGN_TOP_RIGHT, 0, fy);
}

void MtDarkUI::setSpectrumBand(float startMHz, float endMHz, float active, const char *preset, float mStart, float mEnd)
{
    bandStart = startMHz;
    bandEnd = endMHz;
    activeMHz = active;
    meshStart = mStart;
    meshEnd = mEnd;
    presetShort = preset ? preset : "";
    char b[64];
    snprintf(b, sizeof(b), "%.1f", (double)bandStart);
    lv_label_set_text(lblFStart, b);
    snprintf(b, sizeof(b), "%.1f", (double)bandEnd);
    lv_label_set_text(lblFEnd, b);
    snprintf(b, sizeof(b), LV_SYMBOL_DOWN " CH: %.3f MHz (%s)", (double)activeMHz, presetShort.c_str());
    lv_label_set_text(lblFMid, b);
    lv_obj_align(lblFMid, LV_ALIGN_TOP_MID, 0, VIEW_H - 2 * PAD - 12);
}

void MtDarkUI::setSpectrumWaiting(const char *msg)
{
    if (!lblWait)
        return;
    if (msg) {
        lv_label_set_text(lblWait, msg);
        lv_obj_set_hidden(lblWait, false);
    } else {
        lv_obj_set_hidden(lblWait, true);
    }
}

void MtDarkUI::resetPeak()
{
    peak = live;
    renderSpectrum();
}

void MtDarkUI::pushSpectrum(const int16_t *dbm, uint16_t n, float startMHz, float stepMHz)
{
    if (!n)
        return;
    bool reshape = live.size() != n || fabsf(startMHz - specStart) > 0.001f || fabsf(stepMHz - specStep) > 0.0001f;
    specStart = startMHz;
    specStep = stepMHz;
    live.assign(dbm, dbm + n);
    if (reshape) {
        peak = live;
        wf.clear();
    } else {
        for (size_t i = 0; i < n; i++)
            peak[i] = std::max(peak[i], live[i]);
    }
    std::vector<int8_t> row(n);
    for (size_t i = 0; i < n; i++)
        row[i] = (int8_t)std::clamp<int>(live[i], -128, 0);
    wf.push_front(std::move(row));
    while ((int)wf.size() > WF_H)
        wf.pop_back();

    // true median noise floor
    std::vector<int16_t> s = live;
    std::nth_element(s.begin(), s.begin() + s.size() / 2, s.end());
    int nf = s[s.size() / 2];
    char b[48];
    snprintf(b, sizeof(b), "%.0f-%.0fMHz  NF: %d dBm", (double)bandStart, (double)bandEnd, nf);
    lv_label_set_text(lblNf, b);
    bool alarm = nf > SPEC_ALERT_DB;
    lv_obj_set_style_text_color(lblNf, alarm ? col::red() : col::emerald(), 0);
    if (alarm)
        lv_obj_set_hidden(banner, false);
    else
        lv_obj_set_hidden(banner, true);

    setSpectrumWaiting(nullptr);
    if (current == TabScan)
        renderSpectrum();
}

// direct RGB565 pixel writer (fast, no draw pipeline involvement)
namespace
{
struct Px {
    uint8_t *data;
    uint32_t stride;
    int32_t w, h;
    inline void set(int32_t x, int32_t y, uint16_t c)
    {
        if ((uint32_t)x < (uint32_t)w && (uint32_t)y < (uint32_t)h)
            ((uint16_t *)(data + y * stride))[x] = c;
    }
    void fill(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c) // inclusive
    {
        x0 = std::max<int32_t>(0, x0);
        y0 = std::max<int32_t>(0, y0);
        x1 = std::min<int32_t>(w - 1, x1);
        y1 = std::min<int32_t>(h - 1, y1);
        for (int32_t y = y0; y <= y1; y++) {
            uint16_t *row = (uint16_t *)(data + y * stride);
            for (int32_t x = x0; x <= x1; x++)
                row[x] = c;
        }
    }
    void line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
    {
        int32_t dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
        while (true) {
            set(x0, y0, c);
            if (x0 == x1 && y0 == y1)
                break;
            int32_t e2 = 2 * err;
            if (e2 >= dy) {
                err += dy;
                x0 += sx;
            }
            if (e2 <= dx) {
                err += dx;
                y0 += sy;
            }
        }
    }
};

uint16_t c16(lv_color_t c) { return lv_color_to_u16(c); }

uint16_t wfColor(int db)
{
    // dark -> green -> cyan -> amber -> red
    if (db > -75)
        return c16(col::red());
    if (db > -88)
        return c16(col::amber());
    if (db > -100)
        return c16(col::cyan());
    if (db > -106)
        return c16(lv_color_hex(0x0E7A5A));
    if (db > -111)
        return c16(lv_color_hex(0x063B2B));
    return c16(lv_color_hex(0x0A0C10));
}
} // namespace

void MtDarkUI::renderSpectrum()
{
    if (!canvas || !canvasBuf)
        return;
    Px px{(uint8_t *)canvasBuf->data, canvasBuf->header.stride, canvasW, canvasH};
    const int32_t wfH = waterfall ? WF_H : 0;
    const int32_t specH = canvasH - wfH - (waterfall ? 2 : 0);
    auto yOf = [&](int db) {
        db = std::clamp(db, SPEC_DB_MIN, SPEC_DB_MAX);
        return (int32_t)((SPEC_DB_MAX - db) * (specH - 1) / (SPEC_DB_MAX - SPEC_DB_MIN));
    };
    auto xOf = [&](float mhz) { return (int32_t)((mhz - bandStart) / (bandEnd - bandStart) * (canvasW - 1)); };

    px.fill(0, 0, canvasW - 1, canvasH - 1, c16(col::plot()));

    // Meshtastic band + active channel
    px.fill(xOf(meshStart), 0, std::max(xOf(meshEnd), xOf(meshStart) + 2), specH - 1, c16(lv_color_hex(0x0B2E22)));

    // grid
    const uint16_t gridC = c16(lv_color_hex(0x151B26));
    for (int db = -60; db >= -120; db -= 20)
        for (int32_t x = 0; x < canvasW; x += 2)
            px.set(x, yOf(db), gridC);
    for (int i = 1; i < 7; i++)
        for (int32_t y = 0; y < specH; y += 2)
            px.set(i * canvasW / 7, y, gridC);
    // alert threshold (dotted red)
    const uint16_t redC = c16(lv_color_hex(0x7F1D1D));
    for (int32_t x = 0; x < canvasW; x += 4)
        px.set(x, yOf(SPEC_ALERT_DB), redC), px.set(x + 1, yOf(SPEC_ALERT_DB), redC);

    // grid label positions follow the canvas mapping
    int gi = 0;
    for (int db = -60; db >= -100 && gi < (int)gridLabels.size(); db -= 20, gi++)
        lv_obj_set_pos(gridLabels[gi], 3, 27 + yOf(db) - 11);

    const size_t n = live.size();
    if (n) {
        // bars
        for (size_t i = 0; i < n; i++) {
            float f0 = specStart + specStep * (float)i;
            int32_t xa = xOf(f0 - specStep / 2) + 1, xb = xOf(f0 + specStep / 2) - 1;
            if (xb < xa)
                xb = xa;
            int db = live[i];
            uint16_t c = db > -85 ? c16(col::red()) : (db > -105 ? c16(col::cyan()) : c16(col::emerald()));
            px.fill(xa, yOf(db), xb, specH - 1, c);
        }
        // peak hold polyline
        const uint16_t amb = c16(col::amber());
        int32_t lx = -1, ly = 0;
        for (size_t i = 0; i < n && i < peak.size(); i++) {
            int32_t x = xOf(specStart + specStep * (float)i), y = yOf(peak[i]);
            if (lx >= 0) {
                px.line(lx, ly, x, y, amb);
                px.line(lx, ly - 1, x, y - 1, amb);
            }
            lx = x;
            ly = y;
        }
    }

    // active channel marker on top
    const int32_t ax = xOf(activeMHz);
    px.fill(ax, 0, ax, specH - 1, c16(col::emerald()));

    // waterfall
    if (waterfall) {
        const int32_t y0 = specH + 2;
        px.fill(0, specH, canvasW - 1, specH + 1, c16(col::border()));
        for (int32_t r = 0; r < wfH; r++) {
            if (r >= (int32_t)wf.size()) {
                px.fill(0, y0 + r, canvasW - 1, y0 + r, c16(col::bg()));
                continue;
            }
            const auto &row = wf[r];
            for (size_t i = 0; i < row.size(); i++) {
                float f0 = specStart + specStep * (float)i;
                int32_t xa = xOf(f0 - specStep / 2), xb = xOf(f0 + specStep / 2);
                px.fill(xa, y0 + r, xb, y0 + r, wfColor(row[i]));
            }
        }
    }
    lv_obj_invalidate(canvas);
}

// ============================================================================ SETUP (settings list)
static const char *kSettingTitles[] = {"Nome nodo",  "Ruolo",       "Regione",          "Modem LoRa", "Potenza RF",
                                       "Bluetooth",  "WiFi",        "GPS",              "Spegnimento schermo",
                                       "Avvisi audio", "Informazioni", "Riavvia",        "Modalità standard",
                                       "Spegni"};

void MtDarkUI::buildSetup(lv_obj_t *p)
{
    settingsList = lv_obj_create(p);
    noPad(settingsList);
    lv_obj_set_size(settingsList, IN_W, VIEW_H - 2 * PAD);
    lv_obj_set_scrollable(settingsList, true);
    lv_obj_set_scroll_dir(settingsList, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(settingsList, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_flex_flow(settingsList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(settingsList, 4, 0);
    lv_obj_set_style_pad_right(settingsList, 4, 0);

    addSettingsSection(settingsList, "DISPOSITIVO");
    for (SettingId id : {SetName, SetRole, SetRegion, SetPreset, SetPower})
        addSettingRow(settingsList, id, kSettingTitles[id]);

    addSettingsSection(settingsList, "CONNETTIVITÀ");
    for (SettingId id : {SetBluetooth, SetWifi, SetGps})
        addSettingRow(settingsList, id, kSettingTitles[id]);

    addSettingsSection(settingsList, "SCHERMO E AUDIO");
    // brightness: slider row
    lv_obj_t *bl = makeCard(settingsList, IN_W - 4, 32);
    lv_obj_set_style_pad_ver(bl, 0, 0);
    lv_obj_set_style_pad_hor(bl, 10, 0);
    lv_obj_t *blT = makeLabel(bl, F12, col::muted(), "Luminosità");
    lv_obj_align(blT, LV_ALIGN_LEFT_MID, 0, 0);
    slider = lv_slider_create(bl);
    lv_obj_set_size(slider, IN_W - 24 - 84 - 44, 6);
    lv_obj_align(slider, LV_ALIGN_LEFT_MID, 84, 0);
    lv_slider_set_range(slider, 5, 100);
    lv_slider_set_value(slider, 80, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0x334155), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, col::emerald(), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0xE2E8F0), LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 5, LV_PART_KNOB);
    lv_obj_set_style_outline_width(slider, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_bg_color(slider, col::emerald(), (lv_style_selector_t)LV_PART_KNOB | LV_STATE_FOCUS_KEY);
    focusable(slider, TabSetup);
    lblBright = makeLabel(bl, F12, col::emerald(), "80%");
    lv_obj_align(lblBright, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(
        slider,
        [](lv_event_t *e) {
            MtDarkUI &ui = MtDarkUI::instance();
            int v = lv_slider_get_value(lv_event_get_target_obj(e));
            char b[8];
            snprintf(b, sizeof(b), "%d%%", v);
            setText(ui.lblBright, b);
            if (ui.cb.brightness)
                ui.cb.brightness((uint8_t)v);
        },
        LV_EVENT_VALUE_CHANGED, nullptr);
    for (SettingId id : {SetTimeout, SetAlerts})
        addSettingRow(settingsList, id, kSettingTitles[id]);

    addSettingsSection(settingsList, "SISTEMA");
    for (SettingId id : {SetInfo, SetReboot, SetStandardUi, SetShutdown})
        addSettingRow(settingsList, id, kSettingTitles[id]);

    refreshSettings();
}

void MtDarkUI::addSettingsSection(lv_obj_t *list, const char *title)
{
    lv_obj_t *l = makeLabel(list, F12, col::muted(), title); // device-ui font: has accented letters
    lv_obj_set_style_pad_top(l, lv_obj_get_child_count(list) > 1 ? 6 : 0, 0);
    lv_obj_set_style_pad_left(l, 2, 0);
}

void MtDarkUI::addSettingRow(lv_obj_t *list, SettingId id, const char *title)
{
    lv_obj_t *row = lv_button_create(list);
    lv_obj_remove_style_all(row);
    lv_obj_add_style(row, &stCard, 0);
    lv_obj_set_style_bg_color(row, col::cardActive(), LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(row, col::cardActive(), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_pad_ver(row, 0, 0);
    lv_obj_set_style_pad_hor(row, 10, 0);
    lv_obj_set_size(row, IN_W - 4, 32);
    lv_obj_set_scrollable(row, false);
    lv_obj_set_user_data(row, (void *)(uintptr_t)id);
    focusable(row, TabSetup);
    lv_obj_add_event_cb(
        row,
        [](lv_event_t *e) {
            auto sid = (SettingId)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
            MtDarkUI::instance().onSettingClicked(sid);
        },
        LV_EVENT_CLICKED, nullptr);

    const bool danger = id == SetShutdown;
    lv_obj_t *t = makeLabel(row, F12, danger ? col::red() : col::text(), title);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *v = makeLabel(row, F12, col::muted(), "");
    lv_label_set_long_mode(v, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_max_width(v, 170, 0);
    lv_obj_set_width(v, LV_SIZE_CONTENT);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(v, LV_ALIGN_RIGHT_MID, 0, 0);
    setRow[id] = row;
    setVal[id] = v;
}

void MtDarkUI::setSettingsOptions(const SettingsOptions &opts)
{
    setOpts = opts;
    refreshSettings();
}

void MtDarkUI::setSettings(const SettingsView &v)
{
    setView = v;
    refreshSettings();
}

void MtDarkUI::setBrightness(uint8_t percent)
{
    if (!slider)
        return;
    lv_slider_set_value(slider, percent, LV_ANIM_OFF);
    char b[8];
    snprintf(b, sizeof(b), "%d%%", percent);
    setText(lblBright, b);
}

void MtDarkUI::setAlerts(bool enabled)
{
    alertsOn = enabled;
    refreshSettings();
}

static const char *timeoutText(int s, char *buf, size_t len)
{
    if (s <= 0)
        snprintf(buf, len, "mai");
    else if (s < 60)
        snprintf(buf, len, "%d s", s);
    else
        snprintf(buf, len, "%d min", s / 60);
    return buf;
}

void MtDarkUI::refreshSettings()
{
    if (!setVal[SetName])
        return;
    const SettingsView &v = setView;
    char b[96];
    auto put = [&](SettingId id, const char *txt, lv_color_t c) {
        setText(setVal[id], txt);
        setTextColor(setVal[id], c);
        lv_obj_align(setVal[id], LV_ALIGN_RIGHT_MID, 0, 0);
    };
    auto opt = [](const std::vector<std::string> &o, int i, const std::string &fallback) {
        return (i >= 0 && i < (int)o.size()) ? o[i] : (fallback.empty() ? std::string("--") : fallback);
    };

    if (v.longName.empty())
        put(SetName, "--", col::muted());
    else {
        snprintf(b, sizeof(b), "%s (%s)", v.longName.c_str(), v.shortName.c_str());
        put(SetName, b, col::emerald());
    }
    put(SetRole, opt(setOpts.roles, v.roleIdx, v.roleName).c_str(), col::emerald());
    put(SetRegion, opt(setOpts.regions, v.regionIdx, v.regionName).c_str(), col::cyan());
    put(SetPreset, opt(setOpts.presets, v.presetIdx, v.presetName).c_str(), col::cyan());
    snprintf(b, sizeof(b), "%d dBm (%.0f mW)", v.powerDbm, pow(10.0, v.powerDbm / 10.0));
    put(SetPower, v.powerDbm ? b : "--", col::amber());

    if (!v.hasBluetooth)
        put(SetBluetooth, "non presente", col::muted());
    else if (!v.btEnabled)
        put(SetBluetooth, "OFF", col::muted());
    else {
        if (v.btMode == 1)
            snprintf(b, sizeof(b), "ON • PIN %06u", (unsigned)v.btPin);
        else
            snprintf(b, sizeof(b), v.btMode == 2 ? "ON • senza PIN" : "ON • PIN casuale");
        put(SetBluetooth, b, col::cyan());
    }

    if (!v.hasWifi)
        put(SetWifi, "non presente", col::muted());
    else if (!v.wifiEnabled)
        put(SetWifi, v.wifiSsid.empty() ? "OFF" : ("OFF • " + v.wifiSsid).c_str(), col::muted());
    else {
        snprintf(b, sizeof(b), "ON • %s", v.wifiSsid.empty() ? "rete non impostata" : v.wifiSsid.c_str());
        put(SetWifi, b, col::cyan());
    }

    static const char *gps[] = {"OFF", "ON", "non presente"};
    put(SetGps, v.gpsMode >= 0 && v.gpsMode <= 2 ? gps[v.gpsMode] : "--", v.gpsMode == 1 ? col::emerald() : col::muted());
    put(SetTimeout, timeoutText(v.screenTimeout, b, sizeof(b)), col::text());
    put(SetAlerts, alertsOn ? "ON" : "OFF", alertsOn ? col::emerald() : col::muted());
    put(SetInfo, v.firmware.empty() ? "" : v.firmware.c_str(), col::muted());
    put(SetReboot, "", col::muted());
    put(SetStandardUi, "BaseUI", col::muted());
    put(SetShutdown, "", col::muted());
    if (setRow[SetShutdown])
        lv_obj_set_hidden(setRow[SetShutdown], !v.canShutdown);
}

void MtDarkUI::onSettingClicked(SettingId id)
{
    dlgReturnFocus = setRow[id];
    const SettingsView &v = setView;
    static const char *kReboot = "Il nodo si riavvia per applicare la modifica.";
    switch (id) {
    case SetName:
        showText("Nome nodo", "Nome breve: max 4 caratteri. Il nodo si riavvia.", {"Nome lungo", "Nome breve"},
                 {v.longName, v.shortName}, {39, 4}, -1, [this](const std::vector<std::string> &f) {
                     if (!f[0].empty() && !f[1].empty() && cb.setNames)
                         cb.setNames(f[1].c_str(), f[0].c_str());
                 });
        break;
    case SetRole:
        showChoice("Ruolo del nodo", kReboot, setOpts.roles, v.roleIdx, [this](int i) {
            if (cb.setRole && i != setView.roleIdx)
                cb.setRole(i);
        });
        break;
    case SetRegion:
        showChoice("Regione LoRa", "Usa solo la regione del tuo Paese (Italia: EU_868). Il nodo si riavvia.",
                   setOpts.regions, v.regionIdx, [this](int i) {
                       if (cb.setRegion && i != setView.regionIdx)
                           cb.setRegion(i);
                   });
        break;
    case SetPreset:
        showChoice("Modem LoRa", "Tutti i nodi della tua rete devono usare lo stesso preset.", setOpts.presets,
                   v.presetIdx, [this](int i) {
                       if (cb.setPreset && i != setView.presetIdx)
                           cb.setPreset(i);
                   });
        break;
    case SetPower: {
        std::vector<std::string> o;
        int cur = -1;
        for (size_t i = 0; i < setOpts.powersDbm.size(); i++) {
            char b[32];
            snprintf(b, sizeof(b), "%d dBm (%.0f mW)", setOpts.powersDbm[i], pow(10.0, setOpts.powersDbm[i] / 10.0));
            o.push_back(b);
            if (setOpts.powersDbm[i] == v.powerDbm)
                cur = (int)i;
        }
        showChoice("Potenza RF", kReboot, o, cur, [this](int i) {
            if (cb.setPower && setOpts.powersDbm[i] != setView.powerDbm)
                cb.setPower(setOpts.powersDbm[i]);
        });
        break;
    }
    case SetBluetooth:
        if (!v.hasBluetooth)
            break;
        showChoice("Bluetooth",
                   "Serve per collegare l'app Meshtastic. Con il WiFi attivo il firmware spegne il Bluetooth. "
                   "Il nodo si riavvia.",
                   {"Acceso", "Spento"}, v.btEnabled ? 0 : 1, [this](int i) {
                       bool on = i == 0;
                       if (cb.setBluetooth && on != setView.btEnabled)
                           cb.setBluetooth(on);
                   });
        break;
    case SetWifi: {
        if (!v.hasWifi)
            break;
        std::vector<std::string> o = {"Acceso", "Spento", "Imposta rete..."};
        showChoice("WiFi", "Con il WiFi attivo il firmware spegne il Bluetooth. Il nodo si riavvia.", o,
                   v.wifiEnabled ? 0 : 1, [this](int i) {
                       auto askNetwork = [this]() {
                           showText("Rete WiFi", "Il nodo si riavvia e si collega a questa rete.", {"Nome rete (SSID)", "Password"},
                                    {setView.wifiSsid, ""}, {32, 64}, 1, [this](const std::vector<std::string> &f) {
                                        if (!f[0].empty() && cb.setWifiNetwork)
                                            cb.setWifiNetwork(f[0].c_str(), f[1].c_str());
                                    });
                       };
                       if (i == 2 || (i == 0 && setView.wifiSsid.empty())) {
                           closeDialog();
                           askNetwork();
                       } else if (cb.setWifi && (i == 0) != setView.wifiEnabled) {
                           cb.setWifi(i == 0);
                       }
                   });
        break;
    }
    case SetGps:
        if (v.gpsMode == 2 || v.gpsMode < 0)
            break;
        showChoice("GPS", kReboot, {"Acceso", "Spento"}, v.gpsMode == 1 ? 0 : 1, [this](int i) {
            bool on = i == 0;
            if (cb.setGpsEnabled && on != (setView.gpsMode == 1))
                cb.setGpsEnabled(on);
        });
        break;
    case SetTimeout: {
        std::vector<std::string> o;
        int cur = -1;
        for (size_t i = 0; i < setOpts.timeouts.size(); i++) {
            char b[16];
            o.push_back(timeoutText(setOpts.timeouts[i], b, sizeof(b)));
            if (setOpts.timeouts[i] == v.screenTimeout)
                cur = (int)i;
        }
        showChoice("Spegnimento schermo", "Dopo quanto tempo di inattività si spegne lo schermo.", o, cur, [this](int i) {
            setView.screenTimeout = setOpts.timeouts[i];
            if (cb.setScreenTimeout)
                cb.setScreenTimeout(setOpts.timeouts[i]);
            refreshSettings();
        });
        break;
    }
    case SetAlerts:
        alertsOn = !alertsOn;
        if (cb.alerts)
            cb.alerts(alertsOn);
        refreshSettings();
        break;
    case SetInfo: {
        char b[200];
        snprintf(b, sizeof(b), "Nodo: !%08x\nHardware: %s\nFirmware: %s\nInterfaccia: TDeck Dark UI", (unsigned)v.nodeNum,
                 v.hwModel.empty() ? "--" : v.hwModel.c_str(), v.firmware.empty() ? "--" : v.firmware.c_str());
        showMessage("Informazioni", b);
        break;
    }
    case SetReboot:
        showConfirm("Riavvia", "Riavviare il nodo adesso?", "RIAVVIA", false, [this]() {
            if (cb.reboot)
                cb.reboot();
        });
        break;
    case SetStandardUi:
        showConfirm("Modalità standard",
                    "Il T-Deck si riavvia con l'interfaccia classica di Meshtastic (BaseUI) e il Bluetooth acceso. "
                    "Per tornare qui: dall'app Meshtastic imposta Display > Modalità schermo su Color.",
                    "RIAVVIA", false, [this]() {
                        if (cb.rebootStandardUi)
                            cb.rebootStandardUi();
                    });
        break;
    case SetShutdown:
        showConfirm("Spegni", "Spegnere il T-Deck? Per riaccenderlo usa il tasto di accensione.", "SPEGNI", true, [this]() {
            if (cb.shutdown)
                cb.shutdown();
        });
        break;
    default:
        break;
    }
}

// ============================================================================ dialogs
lv_obj_t *MtDarkUI::openDialog(const char *title, const char *note)
{
    closeDialog();
    dlg = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(dlg);
    lv_obj_set_size(dlg, W, H);
    lv_obj_set_style_bg_color(dlg, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(dlg, LV_OPA_70, 0);
    lv_obj_set_clickable(dlg, true); // swallow touches meant for the screen below
    lv_obj_set_scrollable(dlg, false);

    lv_obj_t *box = makeCard(dlg, W - 24, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(box, H - 16, 0);
    lv_obj_set_style_bg_color(box, col::bar(), 0);
    lv_obj_set_style_border_color(box, col::emerald(), 0);
    lv_obj_set_style_pad_all(box, 10, 0);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(box, 6, 0);
    lv_obj_center(box);
    makeLabel(box, F14, col::emerald(), title);
    if (note && *note) {
        lv_obj_t *n = makeLabel(box, F12, col::muted(), note);
        lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_width(n, lv_pct(100));
    }
    dlgFocus.clear();
    dlgFields.clear();
    return box;
}

lv_obj_t *MtDarkUI::dialogButton(lv_obj_t *parent, const char *txt, bool primary, bool danger)
{
    lv_color_t fg = danger ? col::red() : (primary ? col::emerald() : col::muted());
    lv_color_t bg = danger ? col::redDim() : (primary ? col::emeraldDim() : col::card());
    lv_obj_t *b = makeButton(parent, LV_SIZE_CONTENT, 28, txt, fg, bg, primary || danger ? fg : col::border());
    lv_obj_set_style_pad_hor(b, 14, 0);
    lv_obj_add_event_cb(b, onKey, LV_EVENT_KEY, this);
    dlgFocus.push_back(b);
    return b;
}

static lv_obj_t *dialogButtonRow(lv_obj_t *box)
{
    lv_obj_t *row = lv_obj_create(box);
    noPad(row);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 8, 0);
    return row;
}

void MtDarkUI::closeDialog()
{
    if (!dlg)
        return;
    lv_obj_t *d = dlg;
    dlg = nullptr;
    dlgFocus.clear();
    dlgFields.clear();
    lv_obj_delete_async(d); // we may be inside one of its event callbacks
    rebuildGroup();
    if (dlgReturnFocus && current == TabSetup && group) {
        lv_group_focus_obj(dlgReturnFocus);
        lv_obj_scroll_to_view(dlgReturnFocus, LV_ANIM_OFF);
    }
}

void MtDarkUI::showChoice(const char *title, const char *note, const std::vector<std::string> &options, int current_,
                          std::function<void(int)> onPick)
{
    lv_obj_t *box = openDialog(title, note);
    dlgPick = std::move(onPick);
    lv_obj_t *list = lv_obj_create(box);
    noPad(list);
    lv_obj_set_size(list, lv_pct(100), LV_SIZE_CONTENT);
    // keep title + note + list + buttons inside the 240 px screen
    lv_obj_set_style_max_height(list, (note && *note) ? (strlen(note) > 48 ? 70 : 92) : 128, 0);
    lv_obj_set_scrollable(list, true);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 3, 0);
    lv_obj_t *focusFirst = nullptr;
    for (size_t i = 0; i < options.size(); i++) {
        const bool on = (int)i == current_;
        lv_obj_t *b = lv_button_create(list);
        lv_obj_remove_style_all(b);
        lv_obj_set_size(b, lv_pct(100), 26);
        lv_obj_set_style_radius(b, 5, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(b, on ? col::emeraldDim() : col::card(), 0);
        lv_obj_set_style_bg_color(b, col::cardActive(), LV_STATE_FOCUS_KEY);
        lv_obj_add_style(b, &stFocus, LV_STATE_FOCUS_KEY);
        lv_obj_set_style_pad_hor(b, 8, 0);
        lv_obj_set_user_data(b, (void *)(uintptr_t)i);
        lv_obj_t *l = makeLabel(b, F12, on ? col::emerald() : col::text(), options[i].c_str());
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
        if (on) {
            lv_obj_t *ck = makeLabel(b, F10, col::emerald(), LV_SYMBOL_OK);
            lv_obj_align(ck, LV_ALIGN_RIGHT_MID, 0, 0);
            focusFirst = b;
        }
        lv_obj_add_event_cb(b, onKey, LV_EVENT_KEY, this);
        lv_obj_add_event_cb(
            b,
            [](lv_event_t *e) {
                MtDarkUI &ui = MtDarkUI::instance();
                int idx = (int)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
                auto pick = ui.dlgPick;
                ui.closeDialog();
                if (pick)
                    pick(idx);
            },
            LV_EVENT_CLICKED, nullptr);
        dlgFocus.push_back(b);
    }
    lv_obj_t *row = dialogButtonRow(box);
    lv_obj_t *cancel = dialogButton(row, "ANNULLA", false, false);
    lv_obj_add_event_cb(
        cancel, [](lv_event_t *) { MtDarkUI::instance().closeDialog(); }, LV_EVENT_CLICKED, nullptr);
    rebuildGroup();
    if (focusFirst) {
        lv_group_focus_obj(focusFirst);
        lv_obj_scroll_to_view(focusFirst, LV_ANIM_OFF);
    }
}

void MtDarkUI::showConfirm(const char *title, const char *message, const char *okText, bool danger,
                           std::function<void()> onOk)
{
    lv_obj_t *box = openDialog(title, nullptr);
    dlgOk = std::move(onOk);
    lv_obj_t *m = makeLabel(box, F12, col::text(), message);
    lv_label_set_long_mode(m, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(m, lv_pct(100));
    lv_obj_t *row = dialogButtonRow(box);
    lv_obj_t *cancel = dialogButton(row, "ANNULLA", false, false);
    lv_obj_add_event_cb(
        cancel, [](lv_event_t *) { MtDarkUI::instance().closeDialog(); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *ok = dialogButton(row, okText, !danger, danger);
    lv_obj_add_event_cb(
        ok,
        [](lv_event_t *) {
            MtDarkUI &ui = MtDarkUI::instance();
            auto f = ui.dlgOk;
            ui.closeDialog();
            if (f)
                f();
        },
        LV_EVENT_CLICKED, nullptr);
    rebuildGroup();
    lv_group_focus_obj(cancel); // safe default: Enter right away does nothing harmful
}

void MtDarkUI::showText(const char *title, const char *note, const std::vector<std::string> &labels,
                        const std::vector<std::string> &values, const std::vector<int> &maxLen, int passwordField,
                        std::function<void(const std::vector<std::string> &)> onOk)
{
    lv_obj_t *box = openDialog(title, note);
    dlgTextOk = std::move(onOk);
    for (size_t i = 0; i < labels.size(); i++) {
        makeLabel(box, F12, col::muted(), labels[i].c_str());
        lv_obj_t *ta = lv_textarea_create(box);
        lv_obj_remove_style_all(ta);
        lv_obj_add_style(ta, &stCard, 0);
        lv_obj_set_style_pad_ver(ta, 5, 0);
        lv_obj_set_size(ta, lv_pct(100), 28);
        lv_textarea_set_one_line(ta, true);
        lv_textarea_set_max_length(ta, i < maxLen.size() ? maxLen[i] : 32);
        if ((int)i == passwordField)
            lv_textarea_set_password_mode(ta, true);
        lv_textarea_set_text(ta, i < values.size() ? values[i].c_str() : "");
        lv_obj_set_style_text_font(ta, F12, 0);
        lv_obj_set_style_text_color(ta, col::text(), 0);
        lv_obj_set_style_border_color(ta, col::emerald(), LV_STATE_FOCUSED);
        lv_obj_set_style_border_color(ta, col::emerald(), LV_PART_CURSOR);
        lv_obj_set_style_border_width(ta, 0, LV_PART_CURSOR); // cursor only in the focused field
        lv_obj_set_style_border_width(ta, 1, (lv_style_selector_t)LV_PART_CURSOR | LV_STATE_FOCUSED);
        lv_obj_set_style_border_side(ta, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR);
        lv_obj_set_style_bg_opa(ta, LV_OPA_TRANSP, LV_PART_CURSOR);
        lv_obj_add_event_cb(ta, onKey, LV_EVENT_KEY, this);
        // Enter: next field, or OK on the last one
        lv_obj_add_event_cb(
            ta,
            [](lv_event_t *e) {
                MtDarkUI &ui = MtDarkUI::instance();
                lv_obj_t *t = lv_event_get_target_obj(e);
                for (size_t k = 0; k + 1 < ui.dlgFields.size(); k++)
                    if (ui.dlgFields[k] == t) {
                        lv_group_focus_obj(ui.dlgFields[k + 1]);
                        lv_group_set_editing(ui.group, true);
                        return;
                    }
                std::vector<std::string> out;
                for (lv_obj_t *f : ui.dlgFields)
                    out.push_back(lv_textarea_get_text(f));
                auto ok = ui.dlgTextOk;
                ui.closeDialog();
                if (ok)
                    ok(out);
            },
            LV_EVENT_READY, nullptr);
        dlgFields.push_back(ta);
        dlgFocus.push_back(ta);
    }
    lv_obj_t *row = dialogButtonRow(box);
    lv_obj_t *cancel = dialogButton(row, "ANNULLA", false, false);
    lv_obj_add_event_cb(
        cancel, [](lv_event_t *) { MtDarkUI::instance().closeDialog(); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *ok = dialogButton(row, "SALVA", true, false);
    lv_obj_add_event_cb(
        ok,
        [](lv_event_t *) {
            MtDarkUI &ui = MtDarkUI::instance();
            std::vector<std::string> out;
            for (lv_obj_t *f : ui.dlgFields)
                out.push_back(lv_textarea_get_text(f));
            auto f = ui.dlgTextOk;
            ui.closeDialog();
            if (f)
                f(out);
        },
        LV_EVENT_CLICKED, nullptr);
    rebuildGroup();
    if (!dlgFields.empty()) {
        lv_group_focus_obj(dlgFields[0]);
        lv_group_set_editing(group, true);
    }
}

void MtDarkUI::showMessage(const char *title, const char *message)
{
    lv_obj_t *box = openDialog(title, nullptr);
    lv_obj_t *m = makeLabel(box, F12, col::text(), message);
    lv_label_set_long_mode(m, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(m, lv_pct(100));
    lv_obj_t *row = dialogButtonRow(box);
    lv_obj_t *ok = dialogButton(row, "OK", true, false);
    lv_obj_add_event_cb(
        ok, [](lv_event_t *) { MtDarkUI::instance().closeDialog(); }, LV_EVENT_CLICKED, nullptr);
    rebuildGroup();
    lv_group_focus_obj(ok);
}

void MtDarkUI::showBusy(const char *title, const char *message)
{
    lv_obj_t *box = openDialog(title, nullptr);
    lv_obj_t *m = makeLabel(box, F12, col::text(), message);
    lv_label_set_long_mode(m, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(m, lv_pct(100));
    rebuildGroup();
}

// ============================================================================ tick
void MtDarkUI::tick(uint32_t nowMs, uint32_t epochNow)
{
    now = nowMs;
    epoch = epochNow;
    if (flashState != RadioState::Idle && (int32_t)(flashUntil - now) <= 0) {
        flashState = RadioState::Idle;
        refreshPill();
    }
    // throttle the expensive list rebuild: only when visible, at most every 2 s
    if (nodesDirty && (int32_t)(now - nodesRefreshedAt) > 2000) {
        if (current == TabNodes)
            refreshNodesList();
        else {
            updateHomeNodes();
            if (current == TabRadar)
                refreshRadar();
            nodesRefreshedAt = now;
            // keep dirty so the list is rebuilt when opened
        }
    }
    // home "x min ago"
    static uint32_t lastMeta = 0;
    if (lblLastMeta && lastMsgEpoch && now - lastMeta > 5000) {
        lastMeta = now;
        char ago[12];
        fmtAgo(ago, sizeof(ago), epoch, lastMsgEpoch);
        char meta[20];
        snprintf(meta, sizeof(meta), "%s fa", ago);
        setText(lblLastMeta, !strcmp(ago, "ora") ? "adesso" : meta);
    }
}

} // namespace mtdark
