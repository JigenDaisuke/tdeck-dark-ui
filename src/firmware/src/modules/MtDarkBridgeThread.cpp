#include "configuration.h"

#if HAS_TFT && defined(MTDARK_VIEW)

#include "MtDarkBridgeThread.h"
#include "MeshService.h"
#include "MeshTypes.h"
#include "RadioLibInterface.h"
#include "util/MtDarkBridge.h" // device-ui

MtDarkBridgeThread *mtDarkBridgeThread = nullptr;

MtDarkBridgeThread::MtDarkBridgeThread() : concurrency::OSThread("MtDarkBridge", 250) {}

int32_t MtDarkBridgeThread::runOnce()
{
    mtdark::Bridge &bridge = mtdark::Bridge::instance();
    bridge.markAttached();

    // HOME -> "INVIA POSIZIONE": same path as the firmware's own menu (real position, precision rules applied)
    if (bridge.takePositionRequest() && service) {
        const auto result = service->trySendPosition(NODENUM_BROADCAST, true);
        LOG_INFO("MTDark: send position requested, result %d", (int)result);
    }

    mtdark::SpectrumParams p;
    if (!bridge.spectrumWanted(p))
        return 200; // idle: just poll the mailbox

    RadioLibInterface *radio = RadioLibInterface::instance;
    if (!radio)
        return 1000;

    static int16_t samples[mtdark::kMaxSpectrumPoints];
    const uint16_t n = p.points > mtdark::kMaxSpectrumPoints ? mtdark::kMaxSpectrumPoints : p.points;
    if (radio->spectrumSweep(p.startMHz, p.stepMHz, n, samples, p.dwellUs)) {
        bridge.publishSpectrum(samples, n, p);
        return p.periodMs; // give the mesh the radio back between sweeps
    }
    bridge.noteSkippedSweep(); // radio busy with real traffic: try again soon
    return 120;
}

#endif
