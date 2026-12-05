#pragma once

/**
 * TDeck Dark UI for Meshtastic (LVGL 9.x) - 320x240 landscape, T-Deck / T-Deck Plus.
 *
 * Pure LVGL: no protobuf, no radio, no mesh access. The Meshtastic adapter
 * (TFTView_MTDark) pushes data in through the setters and receives user actions
 * through the Callbacks. This keeps the UI testable on a desktop and safe to run
 * in the device-ui task.
 *
 * Navigation without touch (T-Deck keyboard + trackball):
 *   trackball up/down     move focus      trackball press   OK / edit
 *   trackball left/right  on the bottom bar: previous / next tab
 *   keys h c n r s i      Home Chat Nodi Radar Scan Impostazioni (also 1..6)
 *   Esc (or trackball left while typing an empty message) back to the bottom bar
 */

#include "lvgl.h"
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace mtdark
{

struct NodeView {
    uint32_t num = 0;
    std::string shortName;
    std::string longName;
    std::string role; // "CLIENT", "ROUTER", ...
    uint8_t hops = 0xFF;   // 0xFF = unknown
    float snr = NAN;       // NAN = unknown
    int battery = -1;      // -1 unknown, 101 = powered
    uint32_t lastHeard = 0; // epoch seconds
    bool hasPos = false;
    double lat = 0, lon = 0;
};

enum class RadioState : uint8_t { Idle, Rx, Tx, Scan };

/** What the SETUP tab shows. Filled by the adapter from the node's configuration. */
struct SettingsView {
    std::string longName, shortName;
    int roleIdx = -1;       // index in SettingsOptions::roles, -1 = a role not offered (shown by name)
    std::string roleName;
    int regionIdx = -1;
    std::string regionName;
    int presetIdx = -1;
    std::string presetName, presetDetail;
    int powerDbm = 0;
    bool hasBluetooth = true, btEnabled = false;
    int btMode = 0;          // 0 random PIN, 1 fixed PIN, 2 no PIN
    uint32_t btPin = 0;
    bool hasWifi = true, wifiEnabled = false;
    std::string wifiSsid;
    int gpsMode = -1;        // -1 unknown, 0 off, 1 on, 2 not present
    int screenTimeout = 30;  // seconds, 0 = never
    bool canShutdown = true;
    std::string firmware, hwModel;
    uint32_t nodeNum = 0;
};

struct SettingsOptions {
    std::vector<std::string> roles, regions, presets;
    std::vector<int> powersDbm, timeouts;
};

class MtDarkUI
{
  public:
    enum Tab : uint8_t { TabHome = 0, TabChat, TabNodes, TabRadar, TabScan, TabSetup, TabCount };

    struct Callbacks {
        std::function<void(uint32_t conversation, const char *text)> sendText; // conversation: channel 0..7 or node number (DM)
        std::function<void()> sendPosition;
        std::function<void(bool active)> spectrumActive;
        std::function<void(uint8_t percent)> brightness;
        std::function<void(bool enabled)> alerts;
        std::function<void(Tab tab)> tabChanged;
        // settings: each call applies one change (the node may reboot to apply it)
        std::function<void(const char *shortName, const char *longName)> setNames;
        std::function<void(int idx)> setRole, setRegion, setPreset;
        std::function<void(int dbm)> setPower;
        std::function<void(int seconds)> setScreenTimeout;
        std::function<void(bool on)> setBluetooth, setWifi, setGpsEnabled;
        std::function<void(const char *ssid, const char *psk)> setWifiNetwork;
        std::function<void()> reboot, shutdown, rebootStandardUi;
    };

    static MtDarkUI &instance();

    /** Build every screen on `screen` (nullptr = active screen). Call once, after LVGL and input drivers are up. */
    void create(lv_obj_t *screen, const Callbacks &cb);
    /** Call from the UI task (every loop). Handles timeouts, throttled list refreshes. */
    void tick(uint32_t nowMs, uint32_t epochNow);

    void switchTab(Tab tab);
    Tab currentTab() const { return current; }

    // ---- status bar
    void setOwner(const char *name);
    void setRegion(const char *regionAndPreset);
    void setBattery(int percent, bool powered);
    void setGps(int sats, bool fix);
    void flashRadio(RadioState state); // RX/TX shown for ~1.5 s

    // ---- home
    void setChannelUtil(float percent);
    void setLastSnr(float snr);

    // ---- nodes / radar
    void setOwnNode(uint32_t num);
    void upsertNode(const NodeView &n);
    void removeNode(uint32_t num);
    void setOwnPosition(double lat, double lon, bool valid);

    // ---- chat
    void setChannel(uint8_t idx, const char *name, const char *crypto);
    /** name shown on the chip of a direct-message conversation (conversation = node number) */
    void setDirectName(uint32_t node, const char *shortName);
    /** returns an id usable with setMessageStatus for own messages */
    uint32_t addMessage(uint32_t conversation, const char *from, const char *text, uint32_t epoch, bool mine,
                        bool restoring = false);
    void setMessageStatus(uint32_t uiMsgId, int status); // 0 pending, 1 delivered, 2 failed

    // ---- setup
    void setSettingsOptions(const SettingsOptions &opts);
    void setSettings(const SettingsView &v);
    void setBrightness(uint8_t percent);
    void setAlerts(bool enabled);
    /** full-screen notice without buttons, e.g. while the node reboots */
    void showBusy(const char *title, const char *message);
    /** dialog with a message and an OK button */
    void showMessage(const char *title, const char *message);

    // ---- spectrum
    void setSpectrumBand(float startMHz, float endMHz, float activeMHz, const char *presetShort, float meshStartMHz,
                         float meshEndMHz);
    void pushSpectrum(const int16_t *dbm, uint16_t n, float startMHz, float stepMHz);
    void setSpectrumWaiting(const char *msg); // nullptr hides the hint

  private:
    MtDarkUI() = default;

    // building blocks
    void initStyles();
    lv_obj_t *makeCard(lv_obj_t *parent, int32_t w, int32_t h);
    lv_obj_t *makeLabel(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *txt);
    lv_obj_t *makeButton(lv_obj_t *parent, int32_t w, int32_t h, const char *txt, lv_color_t fg, lv_color_t bg,
                         lv_color_t border);
    void focusable(lv_obj_t *obj, Tab tab);

    void buildStatusBar(lv_obj_t *parent);
    void buildDock(lv_obj_t *parent);
    void buildHome(lv_obj_t *p);
    void buildChat(lv_obj_t *p);
    void buildNodes(lv_obj_t *p);
    void buildRadar(lv_obj_t *p);
    void buildScan(lv_obj_t *p);
    void buildSetup(lv_obj_t *p);

    void rebuildGroup();
    void focusDock();
    void setPill(const char *txt, lv_color_t fg, lv_color_t bg);
    void refreshPill();

    // chat helpers
    void selectConversation(uint32_t conv);
    void ensureChip(uint32_t conv);
    lv_obj_t *conversationList(uint32_t conv);
    void sendFromInput();

    // nodes / radar helpers
    void refreshNodesList();
    void refreshRadar();
    void selectRadarNode(int step);
    const NodeView *radarTarget() const;
    void updateHomeNodes();

    // spectrum helpers
    void renderSpectrum();
    void resetPeak();

    // setup helpers
    enum SettingId : uint8_t {
        SetName, SetRole, SetRegion, SetPreset, SetPower, SetBluetooth, SetWifi, SetGps, SetTimeout, SetAlerts,
        SetInfo, SetReboot, SetStandardUi, SetShutdown, SetCount
    };
    void addSettingsSection(lv_obj_t *list, const char *title);
    void addSettingRow(lv_obj_t *list, SettingId id, const char *title);
    void refreshSettings();
    void onSettingClicked(SettingId id);

    // modal dialogs (on the top layer; keyboard/trackball focus moves into them)
    lv_obj_t *openDialog(const char *title, const char *note);
    lv_obj_t *dialogButton(lv_obj_t *parent, const char *txt, bool primary, bool danger);
    void closeDialog();
    void showChoice(const char *title, const char *note, const std::vector<std::string> &options, int current,
                    std::function<void(int)> onPick);
    void showConfirm(const char *title, const char *message, const char *okText, bool danger, std::function<void()> onOk);
    void showText(const char *title, const char *note, const std::vector<std::string> &labels,
                  const std::vector<std::string> &values, const std::vector<int> &maxLen, int passwordField,
                  std::function<void(const std::vector<std::string> &)> onOk);


    // static event trampolines
    static void onKey(lv_event_t *e);
    static void onDockClicked(lv_event_t *e);

    // ------------------------------------------------------------ state
    Callbacks cb;
    Tab current = TabHome;
    lv_group_t *group = nullptr;
    lv_obj_t *root = nullptr;
    lv_obj_t *views[TabCount] = {};
    lv_obj_t *dockBtn[TabCount] = {};
    lv_obj_t *dockIcon[TabCount] = {};
    lv_obj_t *dockText[TabCount] = {};
    std::vector<lv_obj_t *> tabFocus[TabCount];
    uint32_t now = 0, epoch = 0;

    // status bar
    lv_obj_t *lblOwner = nullptr, *lblRegion = nullptr, *lblGps = nullptr, *pill = nullptr, *lblPill = nullptr,
             *lblBatt = nullptr, *battIcon = nullptr;
    RadioState flashState = RadioState::Idle;
    uint32_t flashUntil = 0;

    // home
    lv_obj_t *lblNodes = nullptr, *lblNodesSub = nullptr, *lblSnr = nullptr, *lblChUtil = nullptr;
    lv_obj_t *lblLastCh = nullptr, *lblLastFrom = nullptr, *lblLastMeta = nullptr, *lblLastText = nullptr;
    uint32_t lastMsgEpoch = 0;

    // chat
    struct Conversation {
        lv_obj_t *list = nullptr;
        lv_obj_t *chip = nullptr;
        std::string name;
        std::string crypto;
        uint16_t count = 0;
    };
    std::map<uint32_t, Conversation> convs;
    uint32_t activeConv = 0;
    lv_obj_t *chipRow = nullptr, *lblCrypto = nullptr, *chatArea = nullptr, *chatInput = nullptr, *btnTx = nullptr;
    std::map<uint32_t, lv_obj_t *> msgStatus;
    uint32_t nextMsgId = 1;

    // nodes
    uint32_t ownNode = 0;
    std::map<uint32_t, NodeView> nodes;
    bool nodesDirty = true;
    uint32_t nodesRefreshedAt = 0;
    lv_obj_t *nodeList = nullptr;
    struct NodeRow {
        lv_obj_t *row = nullptr, *name = nullptr, *badge = nullptr, *badgeLbl = nullptr, *sub = nullptr, *snr = nullptr,
                 *right = nullptr;
        uint32_t num = 0;
        int8_t infra = -2;       // cached badge style: -1 none, 0 client, 1 infrastructure
        uint32_t snrColor = 0;   // cached SNR colour
        bool badgeUnplaced = true;
    };
    std::vector<NodeRow> nodeRows; // pooled rows, reused across refreshes
    std::vector<uint32_t> rowOrder;
    size_t visibleRows = 0;
    lv_obj_t *nodeEmpty = nullptr;
    NodeRow &makeNodeRow();
    void fillNodeRow(NodeRow &r, const NodeView &n);
    double ownLat = 0, ownLon = 0;
    bool ownPosValid = false;

    // radar
    lv_obj_t *radar = nullptr, *radarRange = nullptr;
    std::vector<lv_obj_t *> radarDots;
    lv_obj_t *lblTgtName = nullptr, *lblTgtRole = nullptr, *lblTgtDist = nullptr, *lblTgtAz = nullptr, *lblTgtSnr = nullptr;
    uint32_t radarSel = 0;

    // spectrum
    lv_obj_t *canvas = nullptr, *lblNf = nullptr, *banner = nullptr, *btnWf = nullptr, *lblWf = nullptr,
             *lblWait = nullptr, *lblFStart = nullptr, *lblFMid = nullptr, *lblFEnd = nullptr;
    lv_draw_buf_t *canvasBuf = nullptr;
    std::vector<lv_obj_t *> gridLabels;
    int32_t canvasW = 0, canvasH = 0;
    bool waterfall = true;
    std::vector<int16_t> live, peak;
    std::deque<std::vector<int8_t>> wf;
    float specStart = 863.0f, specStep = 0.1f, bandStart = 863.0f, bandEnd = 870.0f, activeMHz = 869.525f,
          meshStart = 869.4f, meshEnd = 869.65f;
    std::string presetShort = "LF";

    // setup
    SettingsOptions setOpts;
    SettingsView setView;
    bool alertsOn = true;
    lv_obj_t *settingsList = nullptr, *slider = nullptr, *lblBright = nullptr;
    lv_obj_t *setRow[SetCount] = {}, *setVal[SetCount] = {};

    // dialog
    lv_obj_t *dlg = nullptr;
    std::vector<lv_obj_t *> dlgFocus;
    lv_obj_t *dlgReturnFocus = nullptr;
    std::vector<lv_obj_t *> dlgFields;
    std::function<void(int)> dlgPick;
    std::function<void()> dlgOk;
    std::function<void(const std::vector<std::string> &)> dlgTextOk;

    // styles
    lv_style_t stCard, stBar, stFocus;
    bool stylesReady = false;
};

} // namespace mtdark
