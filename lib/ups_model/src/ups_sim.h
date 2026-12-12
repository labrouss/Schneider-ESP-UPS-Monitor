// ups_sim.h — fills a Snapshot with plausible Easy UPS 3S data for testing the
// dashboard / API / Fudo integration without a UPS attached.
// Every 10 minutes it simulates a 90-second mains failure.
#pragma once
#include "ups_model.h"

namespace ups {
void simulate(Snapshot& s, uint32_t nowMs);
}
