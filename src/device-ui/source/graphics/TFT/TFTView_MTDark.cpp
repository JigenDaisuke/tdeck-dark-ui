#if HAS_TFT && defined(MTDARK_VIEW)

#include "graphics/view/TFT/TFTView_MTDark.h"
#include "graphics/common/LoRaPresets.h"
#include "graphics/common/ViewController.h"
#include "graphics/driver/DisplayDriver.h"
#include "graphics/driver/DisplayDriverFactory.h"
#include "graphics/view/TFT/mtdark/MtDarkUI.h"
#include "util/ILog.h"
#include "util/MtDarkBridge.h"

#include <Arduino.h>
#if defined(ARCH_ESP32)
#include <esp_sleep.h>
#include <esp_system.h>
#endif
#include <cstdio>
#include <cstring>
#include <ctime>
#include <iterator>
#include <map>

using mtdark::MtDarkUI;
using mtdark::NodeView;

TFTView_MTDark *TFTView_MTDark::gui = nullptr;

namespace
{
std::map<uint32_t, NodeView> nodeViews; // what the UI shows, keyed by node number

// options offered on the SETUP tab (index -> protobuf enum)
const meshtastic_Config_DeviceConfig_Role kRoles[] = {
    meshtastic_Config_DeviceConfig_Role_CLIENT, meshtastic_Config_DeviceConfig_Role_CLIENT_MUTE,
    meshtastic_Config_DeviceConfig_Role_CLIENT_HIDDEN, meshtastic_Config_DeviceConfig_Role_TRACKER};
const char *kRoleNames[] = {"CLIENT", "CLIENT_MUTE", "CLIENT_HIDDEN", "TRACKER"};

const meshtastic_Config_LoRaConfig_ModemPreset kPresets[] = {
    meshtastic_Config_LoRaConfig_ModemPreset_LONG_FAST,   meshtastic_Config_LoRaConfig_ModemPreset_LONG_MODERATE,
    meshtastic_Config_LoRaConfig_ModemPreset_LONG_SLOW,   meshtastic_Config_LoRaConfig_ModemPreset_MEDIUM_FAST,
    meshtastic_Config_LoRaConfig_ModemPreset_MEDIUM_SLOW, meshtastic_Config_LoRaConfig_ModemPreset_SHORT_FAST,
    meshtastic_Config_LoRaConfig_ModemPreset_SHORT_SLOW,  meshtastic_Config_LoRaConfig_ModemPreset_SHORT_TURBO};
const char *kPresetNames[] = {"LONG_FAST",   "LONG_MODERATE", "LONG_SLOW",  "MEDIUM_FAST",
                              "MEDIUM_SLOW", "SHORT_FAST",    "SHORT_SLOW", "SHORT_TURBO"};
const int kPowers[] = {10, 14, 17, 20, 22}; // SX1262 on T-Deck: 22 dBm max
constexpr int kMaxPower = 22;

const char *roleName(int role)
{
    switch (role) {
    case meshtastic_Config_DeviceConfig_Role_CLIENT: return "CLIENT";
    case meshtastic_Config_DeviceConfig_Role_CLIENT_MUTE: return "CLIENT_MUTE";
    case meshtastic_Config_DeviceConfig_Role_ROUTER: return "ROUTER";
    case meshtastic_Config_DeviceConfig_Role_ROUTER_CLIENT: return "ROUTER_CLIENT";
    case meshtastic_Config_DeviceConfig_Role_REPEATER: return "REPEATER";
    case meshtastic_Config_DeviceConfig_Role_TRACKER: return "TRACKER";
    case meshtastic_Config_DeviceConfig_Role_SENSOR: return "SENSOR";
    case meshtastic_Config_DeviceConfig_Role_TAK: return "TAK";
    case meshtastic_Config_DeviceConfig_Role_CLIENT_HIDDEN: return "HIDDEN";
    case meshtastic_Config_DeviceConfig_Role_LOST_AND_FOUND: return "L&F";
    case meshtastic_Config_DeviceConfig_Role_TAK_TRACKER: return "TAK_TRK";
    case meshtastic_Config_DeviceConfig_Role_ROUTER_LATE: return "ROUTER_LATE";
    case meshtastic_Config_DeviceConfig_Role_CLIENT_BASE: return "CLIENT_BASE";
    default: return "";
    }
}

const char *presetShort(meshtastic_Config_LoRaConfig_ModemPreset p)
{
    switch (p) {
    case meshtastic_Config_LoRaConfig_ModemPreset_LONG_FAST: return "LF";
    case meshtastic_Config_LoRaConfig_ModemPreset_LONG_SLOW: return "LS";
    case meshtastic_Config_LoRaConfig_ModemPreset_LONG_MODERATE: return "LM";
    case meshtastic_Config_LoRaConfig_ModemPreset_LONG_TURBO: return "LT";
    case meshtastic_Config_LoRaConfig_ModemPreset_MEDIUM_FAST: return "MF";
    case meshtastic_Config_LoRaConfig_ModemPreset_MEDIUM_SLOW: return "MS";
    case meshtastic_Config_LoRaConfig_ModemPreset_SHORT_FAST: return "SF";
    case meshtastic_Config_LoRaConfig_ModemPreset_SHORT_SLOW: return "SS";
    case meshtastic_Config_LoRaConfig_ModemPreset_SHORT_TURBO: return "ST";
    default: return "CUST";
    }
}

int presetSf(meshtastic_Config_LoRaConfig_ModemPreset p)
{
    switch (p) {
    case meshtastic_Config_LoRaConfig_ModemPreset_SHORT_TURBO:
    case meshtastic_Config_LoRaConfig_ModemPreset_SHORT_FAST: return 7;
    case meshtastic_Config_LoRaConfig_ModemPreset_SHORT_SLOW: return 8;
    case meshtastic_Config_LoRaConfig_ModemPreset_MEDIUM_FAST: return 9;
    case meshtastic_Config_LoRaConfig_ModemPreset_MEDIUM_SLOW: return 10;
    case meshtastic_Config_LoRaConfig_ModemPreset_LONG_TURBO:
    case meshtastic_Config_LoRaConfig_ModemPreset_LONG_FAST:
    case meshtastic_Config_LoRaConfig_ModemPreset_LONG_MODERATE: return 11;
    case meshtastic_Config_LoRaConfig_ModemPreset_LONG_SLOW: return 12;
    default: return 0;
    }
}

const char *cryptoName(const meshtastic_Channel &ch)
{
    if (!ch.has_settings)
        return "";
    switch (ch.settings.psk.size) {
    case 0: return "IN CHIARO";
    case 1: return "PSK DEFAULT";
    case 16: return "AES-128";
    case 32: return "AES-256";
    default: return "PSK";
    }
}

void rebootNotice()
{
    MtDarkUI::instance().showMessage("Impostazione inviata", "Il nodo la applica e, se serve, si riavvia da solo.");
}

uint32_t epochNow()
{
    time_t t;
    time(&t);
    return (uint32_t)t;
}
} // namespace

// ============================================================================ construction
TFTView_MTDark *TFTView_MTDark::instance(void)
{
    if (!gui)
        gui = new TFTView_MTDark(nullptr, DisplayDriverFactory::create(320, 240));
    return gui;
}

TFTView_MTDark *TFTView_MTDark::instance(const DisplayDriverConfig &cfg)
{
    if (!gui)
        gui = new TFTView_MTDark(&cfg, DisplayDriverFactory::create(cfg));
    return gui;
}

TFTView_MTDark::TFTView_MTDark(const DisplayDriverConfig *cfg, DisplayDriver *driver)
    : MeshtasticView(cfg, driver, new ViewController)
{
}

void TFTView_MTDark::init(IClientBase *client)
{
    ILOG_INFO("TFTView_MTDark init (TDeck Dark UI)");
    MeshtasticView::init(client); // display + input drivers, controller
    createUI();                   // draw immediately: the user sees the UI while the node config streams in
    // no boot logo in this view: tell the controller it may request the node config now
    // (ViewController::runOnce only does so from eBootScreenDone on)
    state = MeshtasticView::eBootScreenDone;
}

void TFTView_MTDark::createUI(void)
{
    if (uiCreated)
        return;
    MtDarkUI::Callbacks cb;
    cb.sendText = [this](uint32_t conv, const char *text) { sendText(conv, text); };
    cb.sendPosition = []() { mtdark::Bridge::instance().requestSendPosition(); };
    cb.spectrumActive = [this](bool on) {
        if (!on) {
            mtdark::Bridge::instance().stopSpectrum();
            return;
        }
        mtdark::SpectrumParams p;
        const auto region = haveLoraCfg ? loraCfg.region : meshtastic_Config_LoRaConfig_RegionCode_EU_868;
        if (region == meshtastic_Config_LoRaConfig_RegionCode_EU_868 || region == meshtastic_Config_LoRaConfig_RegionCode_UNSET) {
            p.startMHz = 863.0f; // whole EU SRD 863-870 band
            p.stepMHz = 0.1f;
            p.points = 71;
        } else {
            float fs = LoRaPresets::getFrequencyStart(region), fe = LoRaPresets::getFrequencyEnd(region);
            float step = (fe - fs) / 100.0f;
            if (step < 0.025f)
                step = 0.025f;
            p.startMHz = fs;
            p.stepMHz = step;
            p.points = (uint16_t)((fe - fs) / step) + 1;
            if (p.points > mtdark::kMaxSpectrumPoints)
                p.points = mtdark::kMaxSpectrumPoints;
        }
        refreshRadioLabels(); // band, mesh sub-band and active channel marker
        mtdark::Bridge::instance().requestSpectrum(true, p);
        spectrumOpenedAt = millis();
        MtDarkUI::instance().setSpectrumWaiting("In attesa dello sweep...");
    };
    cb.brightness = [this](uint8_t pct) {
        uint8_t v = (uint8_t)((uint32_t)pct * 255 / 100);
        if (displaydriver->hasLight())
            displaydriver->setBrightness(v);
        uiConfig.screen_brightness = v;
        uiConfigDirtyAt = millis() | 1;
    };
    cb.alerts = [this](bool on) {
        uiConfig.alert_enabled = on;
        uiConfigDirtyAt = millis() | 1;
    };
    // ---- settings: same admin commands as the official MUI (TFTView_320x240)
    cb.setNames = [this](const char *shortName, const char *longName) {
        if (!haveOwnUser)
            return;
        meshtastic_User user = ownUser; // keeps is_licensed, public key, ...
        snprintf(user.short_name, sizeof(user.short_name), "%s", shortName);
        snprintf(user.long_name, sizeof(user.long_name), "%s", longName);
        if (controller->sendConfig(user, ownNode)) {
            ownUser = user;
            nodeViews[ownNode].shortName = user.short_name;
            nodeViews[ownNode].longName = user.long_name;
            pushNode(ownNode);
            pushSettings();
        }
    };
    cb.setRole = [this](int i) {
        if (!haveDeviceCfg || i < 0 || i >= (int)std::size(kRoles))
            return;
        deviceCfg.role = kRoles[i];
        controller->sendConfig(meshtastic_Config_DeviceConfig{deviceCfg}, ownNode);
        rebootNotice();
    };
    cb.setRegion = [this](int i) {
        if (!haveLoraCfg || i < 0 || i >= (int)regionValues.size())
            return;
        loraCfg.region = (meshtastic_Config_LoRaConfig_RegionCode)regionValues[i];
        controller->sendConfig(meshtastic_Config_LoRaConfig{loraCfg}, ownNode);
        rebootNotice();
    };
    cb.setPreset = [this](int i) {
        if (!haveLoraCfg || i < 0 || i >= (int)std::size(kPresets))
            return;
        loraCfg.use_preset = true;
        loraCfg.modem_preset = kPresets[i];
        controller->sendConfig(meshtastic_Config_LoRaConfig{loraCfg}, ownNode);
        rebootNotice();
    };
    cb.setPower = [this](int dbm) {
        if (!haveLoraCfg)
            return;
        loraCfg.tx_power = (int8_t)dbm;
        controller->sendConfig(meshtastic_Config_LoRaConfig{loraCfg}, ownNode);
        rebootNotice();
    };
    cb.setBluetooth = [this](bool on) {
        if (!haveBluetoothCfg)
            return;
        bluetoothCfg.enabled = on;
        controller->sendConfig(meshtastic_Config_BluetoothConfig{bluetoothCfg}, ownNode);
        rebootNotice();
    };
    cb.setWifi = [this](bool on) {
        if (!haveNetworkCfg)
            return;
        networkCfg.wifi_enabled = on;
        controller->sendConfig(meshtastic_Config_NetworkConfig{networkCfg}, ownNode);
        rebootNotice();
    };
    cb.setWifiNetwork = [this](const char *ssid, const char *psk) {
        if (!haveNetworkCfg)
            return;
        snprintf(networkCfg.wifi_ssid, sizeof(networkCfg.wifi_ssid), "%s", ssid);
        snprintf(networkCfg.wifi_psk, sizeof(networkCfg.wifi_psk), "%s", psk);
        networkCfg.wifi_enabled = true;
        controller->sendConfig(meshtastic_Config_NetworkConfig{networkCfg}, ownNode);
        rebootNotice();
    };
    cb.setGpsEnabled = [this](bool on) {
        if (!havePositionCfg)
            return;
        positionCfg.gps_mode =
            on ? meshtastic_Config_PositionConfig_GpsMode_ENABLED : meshtastic_Config_PositionConfig_GpsMode_DISABLED;
        controller->sendConfig(meshtastic_Config_PositionConfig{positionCfg}, ownNode);
        rebootNotice();
    };
    cb.setScreenTimeout = [this](int seconds) {
        uiConfig.screen_timeout = (uint32_t)seconds;
        displaydriver->setScreenTimeout((uint32_t)seconds);
        uiConfigDirtyAt = millis() | 1;
    };
    cb.reboot = [this]() { rebootNow(); };
    cb.shutdown = [this]() { shutdownNow(); };
    cb.rebootStandardUi = [this]() {
        // exactly what the official MUI does: BaseUI ("DEFAULT" display mode) + Bluetooth on, then reboot
        displayCfg.displaymode = meshtastic_Config_DisplayConfig_DisplayMode_DEFAULT;
        bluetoothCfg.enabled = true;
        controller->sendConfig(meshtastic_Config_DisplayConfig{displayCfg}, ownNode);
        controller->sendConfig(meshtastic_Config_BluetoothConfig{bluetoothCfg}, ownNode);
        rebootNow();
    };

    MtDarkUI &ui = MtDarkUI::instance();
    ui.create(nullptr, cb);

    mtdark::SettingsOptions opts;
    opts.roles.assign(std::begin(kRoleNames), std::end(kRoleNames));
    opts.presets.assign(std::begin(kPresetNames), std::end(kPresetNames));
    opts.powersDbm.assign(std::begin(kPowers), std::end(kPowers));
    opts.timeouts = {0, 15, 30, 60, 120, 300, 600};
    regionValues.clear();
    for (int r = (int)_meshtastic_Config_LoRaConfig_RegionCode_MIN + 1; r <= (int)_meshtastic_Config_LoRaConfig_RegionCode_MAX;
         r++) {
        const char *name = LoRaPresets::loRaRegionToString((meshtastic_Config_LoRaConfig_RegionCode)r);
        if (!name || !*name || !strcmp(name, "UNSET") || !strcmp(name, "Unset"))
            continue;
        regionValues.push_back(r);
        opts.regions.push_back(name);
    }
    ui.setSettingsOptions(opts);
    ui.setSpectrumWaiting("In attesa dello sweep...");
    uiCreated = true;
}

// ============================================================================ main loop
void TFTView_MTDark::task_handler(void)
{
    MeshtasticView::task_handler(); // controller + LVGL timers

    if (!uiCreated)
        return;
    const uint32_t ms = millis();
    MtDarkUI &ui = MtDarkUI::instance();
    ui.tick(ms, epochNow());

    if (ui.currentTab() == MtDarkUI::TabScan) {
        static int16_t buf[mtdark::kMaxSpectrumPoints];
        uint16_t n = 0;
        mtdark::SpectrumParams p;
        if (mtdark::Bridge::instance().readSpectrum(spectrumSeq, buf, n, p)) {
            ui.pushSpectrum(buf, n, p.startMHz, p.stepMHz);
        } else if (!mtdark::Bridge::instance().firmwareAttached() && ms - spectrumOpenedAt > 3000) {
            ui.setSpectrumWaiting("Bridge firmware non attivo (vedi LEGGIMI)");
        }
    }

    // persist UI settings a few seconds after the last change (avoid flash wear while sliding)
    if (uiConfigDirtyAt && ms - uiConfigDirtyAt > 3000) {
        uiConfigDirtyAt = 0;
        controller->storeUIConfig(uiConfig);
    }
}

// ============================================================================ config
bool TFTView_MTDark::setupUIConfig(const meshtastic_DeviceUIConfig &cfg)
{
    if (cfg.version == 1) {
        uiConfig = cfg;
    } else {
        ILOG_WARN("invalid uiconfig version %d, using defaults", cfg.version);
        uiConfig = meshtastic_DeviceUIConfig{};
        uiConfig.version = 1;
        uiConfig.screen_brightness = 153;
        uiConfig.screen_timeout = 30;
        uiConfig.alert_enabled = true;
        uiConfig.banner_enabled = true;
        controller->storeUIConfig(uiConfig);
    }
    state = MeshtasticView::eSetupUIConfig;
    createUI();

    if (displaydriver->hasLight())
        displaydriver->setBrightness(uiConfig.screen_brightness);
    displaydriver->setScreenTimeout(uiConfig.screen_timeout);
    MtDarkUI::instance().setBrightness((uint8_t)((uint32_t)uiConfig.screen_brightness * 100 / 255));
    MtDarkUI::instance().setAlerts(uiConfig.alert_enabled);
    return true; // tells the controller the view is ready for node data
}

void TFTView_MTDark::setMyInfo(uint32_t nodeNum, meshtastic_MyNodeInfo_device_id_t device_id)
{
    ownNode = nodeNum;
    MtDarkUI::instance().setOwnNode(nodeNum);
}

void TFTView_MTDark::updateDeviceConfig(const meshtastic_Config_DeviceConfig &cfg)
{
    deviceCfg = cfg;
    haveDeviceCfg = true;
    refreshRadioLabels();
}

void TFTView_MTDark::updateLoRaConfig(const meshtastic_Config_LoRaConfig &cfg)
{
    loraCfg = cfg;
    haveLoraCfg = true;
    refreshRadioLabels();
}

void TFTView_MTDark::updateChannelConfig(const meshtastic_Channel &ch)
{
    if (ch.index < 0 || ch.index >= c_max_channels)
        return;
    if (ch.role == meshtastic_Channel_Role_DISABLED)
        return;
    const char *name = ch.has_settings ? ch.settings.name : "";
    if (ch.role == meshtastic_Channel_Role_PRIMARY) {
        strncpy(primaryChannelName, name, sizeof(primaryChannelName) - 1);
        if (!name[0] && haveLoraCfg && loraCfg.use_preset)
            name = LoRaPresets::modemPresetToString(loraCfg.modem_preset);
        refreshRadioLabels();
    }
    MtDarkUI::instance().setChannel((uint8_t)ch.index, name[0] ? name : "Primario", cryptoName(ch));
}

void TFTView_MTDark::refreshRadioLabels(void)
{
    if (!uiCreated || !haveLoraCfg)
        return;
    MtDarkUI &ui = MtDarkUI::instance();
    const char *ps = loraCfg.use_preset ? presetShort(loraCfg.modem_preset) : "CUST";
    char b[48];
    snprintf(b, sizeof(b), "%s %s", LoRaPresets::loRaRegionToString(loraCfg.region), ps);
    ui.setRegion(b);

    // active frequency, same rules as the firmware: override, else channel slot (0 = hashed default)
    float freq = 0;
    if (loraCfg.override_frequency > 0) {
        freq = loraCfg.override_frequency + loraCfg.frequency_offset;
    } else if (loraCfg.region != meshtastic_Config_LoRaConfig_RegionCode_UNSET) {
        uint32_t slot = loraCfg.channel_num ? loraCfg.channel_num
                                            : LoRaPresets::getDefaultSlot(loraCfg.region, loraCfg.modem_preset,
                                                                          primaryChannelName);
        freq = LoRaPresets::getRadioFreq(loraCfg.region, loraCfg.modem_preset, slot) + loraCfg.frequency_offset;
    }
    const auto region = loraCfg.region;
    float meshStart = LoRaPresets::getFrequencyStart(region), meshEnd = LoRaPresets::getFrequencyEnd(region);
    float bandStart = meshStart, bandEnd = meshEnd;
    if (region == meshtastic_Config_LoRaConfig_RegionCode_EU_868) {
        bandStart = 863.0f;
        bandEnd = 870.0f;
    }
    ui.setSpectrumBand(bandStart, bandEnd, freq, ps, meshStart, meshEnd);

    pushSettings();
}

void TFTView_MTDark::pushSettings(void)
{
    if (!uiCreated)
        return;
    mtdark::SettingsView v;
    if (haveOwnUser) {
        v.longName = ownUser.long_name;
        v.shortName = ownUser.short_name;
    }
    if (haveDeviceCfg) {
        v.roleName = roleName(deviceCfg.role);
        for (size_t i = 0; i < std::size(kRoles); i++)
            if (kRoles[i] == deviceCfg.role)
                v.roleIdx = (int)i;
    }
    if (haveLoraCfg) {
        v.regionName = LoRaPresets::loRaRegionToString(loraCfg.region);
        for (size_t i = 0; i < regionValues.size(); i++)
            if (regionValues[i] == (int)loraCfg.region)
                v.regionIdx = (int)i;
        if (loraCfg.use_preset) {
            for (size_t i = 0; i < std::size(kPresets); i++)
                if (kPresets[i] == loraCfg.modem_preset)
                    v.presetIdx = (int)i;
            v.presetName = LoRaPresets::modemPresetToString(loraCfg.modem_preset);
        } else {
            v.presetName = "personalizzato";
        }
        v.powerDbm = loraCfg.tx_power <= 0 || loraCfg.tx_power > kMaxPower ? kMaxPower : loraCfg.tx_power;
    }
    v.hasBluetooth = hasBluetooth;
    if (haveBluetoothCfg) {
        v.btEnabled = bluetoothCfg.enabled;
        v.btMode = (int)bluetoothCfg.mode;
        v.btPin = bluetoothCfg.fixed_pin;
    }
    v.hasWifi = hasWifi;
    if (haveNetworkCfg) {
        v.wifiEnabled = networkCfg.wifi_enabled;
        v.wifiSsid = networkCfg.wifi_ssid;
    }
    if (havePositionCfg)
        v.gpsMode = (int)positionCfg.gps_mode;
    v.screenTimeout = (int)uiConfig.screen_timeout;
    v.canShutdown = canShutdown;
    v.firmware = fwVersion;
    v.hwModel = hwModel == meshtastic_HardwareModel_T_DECK ? "LILYGO T-Deck" : std::to_string(hwModel);
    v.nodeNum = ownNode;
    MtDarkUI::instance().setSettings(v);
}

void TFTView_MTDark::updateNetworkConfig(const meshtastic_Config_NetworkConfig &cfg)
{
    networkCfg = cfg;
    haveNetworkCfg = true;
    pushSettings();
}

void TFTView_MTDark::updateBluetoothConfig(const meshtastic_Config_BluetoothConfig &cfg, uint32_t id)
{
    bluetoothCfg = cfg;
    haveBluetoothCfg = true;
    pushSettings();
}

void TFTView_MTDark::updatePositionConfig(const meshtastic_Config_PositionConfig &cfg)
{
    positionCfg = cfg;
    havePositionCfg = true;
    pushSettings();
}

void TFTView_MTDark::updateDisplayConfig(const meshtastic_Config_DisplayConfig &cfg)
{
    displayCfg = cfg;
    haveDisplayCfg = true;
}

void TFTView_MTDark::setDeviceMetaData(int hw_model, const char *version, bool has_bluetooth, bool has_wifi, bool has_eth,
                                       bool can_shutdown)
{
    hwModel = hw_model;
    snprintf(fwVersion, sizeof(fwVersion), "%s", version ? version : "");
    hasBluetooth = has_bluetooth;
    hasWifi = has_wifi;
    canShutdown = can_shutdown;
    pushSettings();
}

// reboot / shutdown: same sequence as the official MUI (admin request; local fallback when standalone)
void TFTView_MTDark::rebootNow(void)
{
    MtDarkUI::instance().showBusy("Riavvio", "Il nodo si sta riavviando...");
    controller->requestReboot(5, ownNode);
    if (controller->isStandalone())
        lv_timer_create(timerReboot, 4000, nullptr);
}

void TFTView_MTDark::shutdownNow(void)
{
    MtDarkUI::instance().showBusy("Spegnimento", "Il T-Deck si sta spegnendo...");
    controller->requestShutdown(5, ownNode);
    if (controller->isStandalone())
        lv_timer_create(timerShutdown, 4000, nullptr);
}

void TFTView_MTDark::timerReboot(lv_timer_t *t)
{
    ILOG_INFO("MTDark: rebooting...");
    gui->controller->stop();
    delay(4000);
#if defined(ARCH_PORTDUINO)
    extern void reboot();
    reboot();
#elif defined(ARCH_ESP32)
    esp_restart();
#endif
}

void TFTView_MTDark::timerShutdown(lv_timer_t *t)
{
    ILOG_INFO("MTDark: shutdown...");
    gui->controller->stop();
    delay(1000);
#if defined(ARCH_PORTDUINO)
    exit(2);
#elif defined(ARCH_ESP32)
    esp_deep_sleep_start();
#endif
}

// ============================================================================ nodes
const char *TFTView_MTDark::nodeName(uint32_t nodeNum)
{
    auto it = nodeViews.find(nodeNum);
    if (it != nodeViews.end()) {
        if (!it->second.longName.empty())
            return it->second.longName.c_str();
        if (!it->second.shortName.empty())
            return it->second.shortName.c_str();
    }
    static char buf[12];
    snprintf(buf, sizeof(buf), "!%08x", (unsigned)nodeNum);
    return buf;
}

void TFTView_MTDark::pushNode(uint32_t nodeNum)
{
    auto it = nodeViews.find(nodeNum);
    if (it == nodeViews.end())
        return;
    MtDarkUI &ui = MtDarkUI::instance();
    ui.upsertNode(it->second);
    if (nodeNum == ownNode) {
        // the status bar shows our own long name (callsign) - truncated to fit
        char own[14];
        const std::string &nm = it->second.longName.empty() ? it->second.shortName : it->second.longName;
        snprintf(own, sizeof(own), "%s", nm.c_str());
        ui.setOwner(own);
    }
}

void TFTView_MTDark::addOrUpdateNode(uint32_t nodeNum, uint8_t channel, uint32_t lastHeard, eRole role, bool hasKey,
                                     bool viaMqtt)
{
    MeshtasticView::addOrUpdateNode(nodeNum, channel, lastHeard, role, hasKey, viaMqtt); // builds a placeholder user
}

void TFTView_MTDark::addOrUpdateNode(uint32_t nodeNum, uint8_t channel, uint32_t lastHeard, const meshtastic_User &cfg)
{
    known.insert(nodeNum);
    if (nodeNum == ownNode && ownNode) {
        ownUser = cfg;
        haveOwnUser = true;
    }
    NodeView &n = nodeViews[nodeNum];
    n.num = nodeNum;
    n.shortName = cfg.short_name;
    n.longName = cfg.long_name;
    n.role = roleName(cfg.role);
    if (lastHeard)
        n.lastHeard = lastHeard;
    nodeCount = (uint32_t)nodeViews.size();
    pushNode(nodeNum);
    if (nodeNum == ownNode)
        pushSettings();
}

void TFTView_MTDark::addNode(uint32_t nodeNum, uint8_t channel, const char *userShort, const char *userLong, uint32_t lastHeard,
                             eRole role, bool hasKey, bool viaMqtt)
{
    known.insert(nodeNum);
    NodeView &n = nodeViews[nodeNum];
    n.num = nodeNum;
    n.shortName = userShort ? userShort : "";
    n.longName = userLong ? userLong : "";
    n.role = roleName((int)role);
    if (lastHeard)
        n.lastHeard = lastHeard;
    pushNode(nodeNum);
}

void TFTView_MTDark::updateNode(uint32_t nodeNum, uint8_t channel, const meshtastic_User &cfg)
{
    addOrUpdateNode(nodeNum, channel, 0, cfg);
}

void TFTView_MTDark::updatePosition(uint32_t nodeNum, int32_t lat, int32_t lon, int32_t alt, uint32_t sats, uint32_t precision)
{
    NodeView &n = nodeViews[nodeNum];
    n.num = nodeNum;
    n.hasPos = (lat != 0 || lon != 0);
    n.lat = lat * 1e-7;
    n.lon = lon * 1e-7;
    if (nodeNum == ownNode) {
        MtDarkUI::instance().setOwnPosition(n.lat, n.lon, n.hasPos);
        MtDarkUI::instance().setGps(sats ? (int)sats : -1, n.hasPos);
    }
    if (known.count(nodeNum))
        pushNode(nodeNum);
}

void TFTView_MTDark::updateMetrics(uint32_t nodeNum, const meshtastic_DeviceMetrics &metrics)
{
    NodeView &n = nodeViews[nodeNum];
    n.num = nodeNum;
    if (metrics.has_battery_level)
        n.battery = (int)metrics.battery_level;
    if (nodeNum == ownNode) {
        MtDarkUI &ui = MtDarkUI::instance();
        if (metrics.has_battery_level)
            ui.setBattery((int)metrics.battery_level, metrics.battery_level > 100);
        if (metrics.has_channel_utilization)
            ui.setChannelUtil(metrics.channel_utilization);
    }
    if (known.count(nodeNum))
        pushNode(nodeNum);
}

void TFTView_MTDark::updateSignalStrength(uint32_t nodeNum, int32_t rssi, float snr)
{
    if (nodeNum == ownNode || snr == 0.0f)
        return; // locally generated packets carry no SNR
    NodeView &n = nodeViews[nodeNum];
    n.num = nodeNum;
    n.snr = snr;
    MtDarkUI::instance().setLastSnr(snr);
    if (known.count(nodeNum))
        pushNode(nodeNum);
}

void TFTView_MTDark::updateHopsAway(uint32_t nodeNum, uint8_t hopsAway)
{
    NodeView &n = nodeViews[nodeNum];
    n.num = nodeNum;
    n.hops = hopsAway;
    if (known.count(nodeNum))
        pushNode(nodeNum);
}

void TFTView_MTDark::updateLastHeard(uint32_t nodeNum)
{
    NodeView &n = nodeViews[nodeNum];
    n.num = nodeNum;
    n.lastHeard = epochNow();
    if (known.count(nodeNum))
        pushNode(nodeNum);
}

void TFTView_MTDark::removeNode(uint32_t nodeNum)
{
    known.erase(nodeNum);
    nodeViews.erase(nodeNum);
    MtDarkUI::instance().removeNode(nodeNum);
}

bool TFTView_MTDark::hasKnownNodeForPacket(uint32_t nodeNum) const { return known.count(nodeNum) != 0; }

void TFTView_MTDark::packetReceived(const meshtastic_MeshPacket &p)
{
    MeshtasticView::packetReceived(p); // registers unknown senders
    if (p.from != ownNode) {
        updateLastHeard(p.from);
        if (p.hop_start >= p.hop_limit && p.hop_start > 0)
            updateHopsAway(p.from, (uint8_t)(p.hop_start - p.hop_limit));
        MtDarkUI::instance().flashRadio(mtdark::RadioState::Rx);
    }
}

void TFTView_MTDark::updateTime(uint32_t time) {}

// ============================================================================ messages
void TFTView_MTDark::sendText(uint32_t conv, const char *text)
{
    uint32_t to = UINT32_MAX;
    uint8_t ch = 0;
    bool usePkc = false;
    if (conv < c_max_channels) {
        ch = (uint8_t)conv;
    } else {
        to = conv;
        usePkc = true; // firmware falls back to channel crypto if it has no key for the node
    }
    const uint8_t hopLimit = haveLoraCfg && loraCfg.hop_limit ? (uint8_t)loraCfg.hop_limit : 3;

    MtDarkUI &ui = MtDarkUI::instance();
    const uint32_t uiId = ui.addMessage(conv, nodeName(ownNode), text, epochNow(), true);
    const uint32_t requestId = requests.addRequest(conv, ResponseHandler::TextMessageRequest, (void *)(uintptr_t)uiId);
    controller->sendTextMessage(to, ch, hopLimit, epochNow(), requestId, usePkc, text);
}

void TFTView_MTDark::textMessageStatus(uint32_t requestId, LogMessage::MsgStatus status)
{
    const auto req = requests.findRequest(requestId, ResponseHandler::TextMessageRequest);
    if (req.type != ResponseHandler::TextMessageRequest)
        return;
    const uint32_t uiId = (uint32_t)(uintptr_t)req.cookie;
    if (status == LogMessage::eAcked || status == LogMessage::eHeard)
        MtDarkUI::instance().setMessageStatus(uiId, 1);
    else if (status == LogMessage::eFailed || status == LogMessage::eNoResponse)
        MtDarkUI::instance().setMessageStatus(uiId, 2);
    if (status == LogMessage::eAcked || status == LogMessage::eFailed || status == LogMessage::eNoResponse)
        requests.removeRequest(requestId);
}

void TFTView_MTDark::newMessage(uint32_t from, uint32_t to, uint8_t ch, const char *msg, uint32_t &msgtime, bool restore)
{
    const uint32_t when = msgtime ? msgtime : epochNow();
    if (!msgtime)
        msgtime = when;
    const uint32_t conv = (to == UINT32_MAX) ? ch : from;
    MtDarkUI &ui = MtDarkUI::instance();
    if (conv >= c_max_channels) {
        // direct message: the chip shows the sender's short name
        auto it = nodeViews.find(from);
        ui.setDirectName(conv, it != nodeViews.end() && !it->second.shortName.empty() ? it->second.shortName.c_str() : nullptr);
    }
    ui.addMessage(conv, nodeName(from), msg, when, from == ownNode, restore);
    if (!restore)
        unreadMessages++;
}

void TFTView_MTDark::restoreMessage(const LogMessage &msg)
{
    if (msg.trashFlag)
        return;
    char text[messagePayloadSize + 1];
    size_t len = msg._size < messagePayloadSize ? msg._size : messagePayloadSize;
    memcpy(text, msg.bytes, len);
    text[len] = '\0';

    uint32_t conv;
    bool mine = msg.from == ownNode;
    if (msg.to == UINT32_MAX) {
        conv = msg.ch;
    } else {
        conv = mine ? msg.to : msg.from;
        auto it = nodeViews.find(conv);
        MtDarkUI::instance().setDirectName(
            conv, it != nodeViews.end() && !it->second.shortName.empty() ? it->second.shortName.c_str() : nullptr);
    }
    uint32_t id = MtDarkUI::instance().addMessage(conv, nodeName(msg.from), text, (uint32_t)msg.time, mine, true);
    if (mine)
        MtDarkUI::instance().setMessageStatus(id, msg.status == LogMessage::eFailed || msg.status == LogMessage::eNoResponse
                                                      ? 2
                                                      : 1);
}

void TFTView_MTDark::notifyMessagesRestored(void)
{
    MeshtasticView::notifyMessagesRestored(); // state = eRunning
}

#endif
