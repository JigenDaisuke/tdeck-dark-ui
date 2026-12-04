#pragma once

/**
 * MtDarkBridge - thread-safe mailbox between the TDeck Dark UI view (device-ui task)
 * and the firmware side (radio / mesh service context).
 *
 * The view never touches the radio or the mesh service directly: it only posts requests
 * here. A firmware OSThread (MtDarkBridgeThread) services them in the correct context,
 * where RadioLibInterface's locking rules are respected.
 *
 * Header-only on purpose: both device-ui and the firmware include it, and on standalone
 * devices (T-Deck) they live in the same binary.
 */

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>

namespace mtdark
{

constexpr uint16_t kMaxSpectrumPoints = 160;

struct SpectrumParams {
    float startMHz = 863.0f;  // first sample
    float stepMHz = 0.1f;     // spacing between samples
    uint16_t points = 71;     // 863.0 .. 870.0 MHz
    uint16_t dwellUs = 600;   // RX settle time per step before reading RSSI
    uint16_t periodMs = 450;  // pause between sweeps (radio is back on the mesh meanwhile)
};

class Bridge
{
  public:
    static Bridge &instance()
    {
        static Bridge bridge;
        return bridge;
    }

    // ---------------------------------------------------------------- UI side
    void requestSpectrum(bool active, const SpectrumParams &params)
    {
        std::lock_guard<std::mutex> lock(mtx);
        req = params;
        if (req.points > kMaxSpectrumPoints)
            req.points = kMaxSpectrumPoints;
        spectrumOn = active;
    }

    void stopSpectrum()
    {
        std::lock_guard<std::mutex> lock(mtx);
        spectrumOn = false;
    }

    /** Copy the latest sweep if it is newer than lastSeq. Returns true when out/n were filled. */
    bool readSpectrum(uint32_t &lastSeq, int16_t *out, uint16_t &n, SpectrumParams &params)
    {
        std::lock_guard<std::mutex> lock(mtx);
        if (seq == lastSeq || dataPoints == 0)
            return false;
        memcpy(out, data, dataPoints * sizeof(int16_t));
        n = dataPoints;
        params = dataParams;
        lastSeq = seq;
        return true;
    }

    void requestSendPosition() { positionRequested.store(true); }

    /** True once the firmware thread has run at least once (lets the UI show a hint otherwise). */
    bool firmwareAttached() const { return attached.load(); }
    uint32_t skippedSweeps() const { return skipped.load(); }

    // ---------------------------------------------------------- firmware side
    void markAttached() { attached.store(true); }

    bool spectrumWanted(SpectrumParams &params)
    {
        std::lock_guard<std::mutex> lock(mtx);
        params = req;
        return spectrumOn;
    }

    void publishSpectrum(const int16_t *samples, uint16_t n, const SpectrumParams &params)
    {
        std::lock_guard<std::mutex> lock(mtx);
        if (n > kMaxSpectrumPoints)
            n = kMaxSpectrumPoints;
        memcpy(data, samples, n * sizeof(int16_t));
        dataPoints = n;
        dataParams = params;
        seq++;
    }

    void noteSkippedSweep() { skipped.fetch_add(1); }

    bool takePositionRequest() { return positionRequested.exchange(false); }

  private:
    Bridge() = default;

    std::mutex mtx;
    SpectrumParams req{};
    SpectrumParams dataParams{};
    bool spectrumOn = false;
    int16_t data[kMaxSpectrumPoints] = {};
    uint16_t dataPoints = 0;
    uint32_t seq = 0;

    std::atomic<bool> positionRequested{false};
    std::atomic<bool> attached{false};
    std::atomic<uint32_t> skipped{0};
};

} // namespace mtdark
