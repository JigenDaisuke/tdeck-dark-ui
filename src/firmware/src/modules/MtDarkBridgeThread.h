#pragma once

#include "concurrency/OSThread.h"

/**
 * Firmware half of the TDeck Dark UI bridge (see device-ui include/util/MtDarkBridge.h).
 *
 * Runs on the main cooperative thread - the same context as the radio driver - and services
 * the requests the view posts: RSSI spectrum sweeps while the SCAN tab is open, and
 * "send my position" from the HOME tab. The view itself never touches radio or mesh service.
 */
class MtDarkBridgeThread : public concurrency::OSThread
{
  public:
    MtDarkBridgeThread();

  protected:
    int32_t runOnce() override;
};

extern MtDarkBridgeThread *mtDarkBridgeThread;
