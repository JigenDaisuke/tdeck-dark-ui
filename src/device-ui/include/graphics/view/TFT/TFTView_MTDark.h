#pragma once

#include "graphics/common/MeshtasticView.h"
#include <set>
#include <vector>

/**
 * @brief TDeck Dark UI view (320x240) for T-Deck / T-Deck Plus.
 *
 * Adapter between the Meshtastic view callbacks (MeshtasticView / ViewController) and the
 * pure-LVGL MtDarkUI. Selected at build time with -D MTDARK_VIEW (on top of VIEW_320x240,
 * which still provides the generated fonts and boot assets).
 *
 * Radio-level features (spectrum sweep, "send my position") are requested through
 * mtdark::Bridge and executed by the firmware's MtDarkBridgeThread, never from this task.
 */
class TFTView_MTDark : public MeshtasticView
{
  public:
    void init(IClientBase *client) override;
    void task_handler(void) override;

    bool setupUIConfig(const meshtastic_DeviceUIConfig &uiconfig) override;
    void setMyInfo(uint32_t nodeNum, meshtastic_MyNodeInfo_device_id_t device_id) override;

    void addOrUpdateNode(uint32_t nodeNum, uint8_t channel, uint32_t lastHeard, eRole role, bool hasKey, bool viaMqtt) override;
    void addOrUpdateNode(uint32_t nodeNum, uint8_t channel, uint32_t lastHeard, const meshtastic_User &cfg) override;
    void addNode(uint32_t nodeNum, uint8_t channel, const char *userShort, const char *userLong, uint32_t lastHeard, eRole role,
                 bool hasKey, bool viaMqtt) override;
    void updateNode(uint32_t nodeNum, uint8_t channel, const meshtastic_User &cfg) override;
    void updatePosition(uint32_t nodeNum, int32_t lat, int32_t lon, int32_t alt, uint32_t sats, uint32_t precision) override;
    void updateMetrics(uint32_t nodeNum, const meshtastic_DeviceMetrics &metrics) override;
    void updateSignalStrength(uint32_t nodeNum, int32_t rssi, float snr) override;
    void updateHopsAway(uint32_t nodeNum, uint8_t hopsAway) override;
    void updateLastHeard(uint32_t nodeNum) override;
    void removeNode(uint32_t nodeNum) override;
    bool hasKnownNodeForPacket(uint32_t nodeNum) const override;

    void updateChannelConfig(const meshtastic_Channel &ch) override;
    void updateDeviceConfig(const meshtastic_Config_DeviceConfig &cfg) override;
    void updateLoRaConfig(const meshtastic_Config_LoRaConfig &cfg) override;
    void updateNetworkConfig(const meshtastic_Config_NetworkConfig &cfg) override;
    void updateBluetoothConfig(const meshtastic_Config_BluetoothConfig &cfg, uint32_t id = 0) override;
    void updatePositionConfig(const meshtastic_Config_PositionConfig &cfg) override;
    void updateDisplayConfig(const meshtastic_Config_DisplayConfig &cfg) override;
    void setDeviceMetaData(int hw_model, const char *version, bool has_bluetooth, bool has_wifi, bool has_eth,
                           bool can_shutdown) override;

    void packetReceived(const meshtastic_MeshPacket &p) override;
    void newMessage(uint32_t from, uint32_t to, uint8_t ch, const char *msg, uint32_t &msgtime, bool restore = false) override;
    void restoreMessage(const LogMessage &msg) override;
    void textMessageStatus(uint32_t requestId, LogMessage::MsgStatus status) override;
    void notifyMessagesRestored(void) override;
    void updateTime(uint32_t time) override;

  private:
    friend class ViewFactory;
    static TFTView_MTDark *instance(void);
    static TFTView_MTDark *instance(const DisplayDriverConfig &cfg);
    TFTView_MTDark(const DisplayDriverConfig *cfg, DisplayDriver *driver);

    void createUI(void);
    void pushNode(uint32_t nodeNum);
    void refreshRadioLabels(void);
    void sendText(uint32_t conversation, const char *text);
    void pushSettings(void);
    void rebootNow(void);
    void shutdownNow(void);
    static void timerReboot(lv_timer_t *t);
    static void timerShutdown(lv_timer_t *t);
    const char *nodeName(uint32_t nodeNum);

    static TFTView_MTDark *gui;

    std::set<uint32_t> known;
    bool uiCreated = false;
    meshtastic_DeviceUIConfig uiConfig{};
    meshtastic_Config_DeviceConfig deviceCfg{};
    meshtastic_Config_LoRaConfig loraCfg{};
    meshtastic_Config_NetworkConfig networkCfg{};
    meshtastic_Config_BluetoothConfig bluetoothCfg{};
    meshtastic_Config_PositionConfig positionCfg{};
    meshtastic_Config_DisplayConfig displayCfg{};
    meshtastic_User ownUser{};
    bool haveDeviceCfg = false, haveLoraCfg = false, haveNetworkCfg = false, haveBluetoothCfg = false,
         havePositionCfg = false, haveDisplayCfg = false, haveOwnUser = false;
    char fwVersion[24] = {};
    int hwModel = 0;
    bool hasBluetooth = true, hasWifi = true, canShutdown = true;
    std::vector<int> regionValues; // index in the SETUP region list -> RegionCode
    char primaryChannelName[16] = {};
    uint32_t uiConfigDirtyAt = 0;
    uint32_t spectrumSeq = 0;
    uint32_t spectrumOpenedAt = 0;
};
