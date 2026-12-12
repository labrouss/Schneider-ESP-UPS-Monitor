// Host test: renders every writer for a normal and an outage snapshot into
// files under the given directory so they can be validated (JSON parse,
// Prometheus text format). Build: see tools/run_tests.sh
#include <cstdio>
#include <string>

#include "ups_model.h"
#include "ups_sim.h"

struct StrSink : Sink {
  std::string s;
  void write(const char* p, size_t n) override { s.append(p, n); }
};

static void dump(const std::string& dir, const char* name, const std::string& body) {
  std::string path = dir + "/" + name;
  FILE* f = std::fopen(path.c_str(), "w");
  std::fwrite(body.data(), 1, body.size(), f);
  std::fclose(f);
}

int main(int argc, char** argv) {
  std::string dir = argc > 1 ? argv[1] : "/tmp";
  ups::DeviceInfo d;
  d.fwVersion = "1.0.0";
  d.hostname = "ups-monitor";
  d.ip = "10.0.0.50";
  d.mac = "AA:BB:CC:DD:EE:FF";
  d.rssi = -61;
  d.uptimeS = 1234;
  d.freeHeap = 31000;
  d.commOk = true;
  d.lastOkAgeS = 2;
  d.polls = 100;
  d.errors = 1;
  d.lastError = "crc \"mismatch\"";  // exercise escaping
  d.mbMode = "rtu";
  d.mbBaud = 9600;
  d.mbSlave = 1;
  d.pollMs = 5000;

  struct Case { const char* tag; uint32_t ms; bool comm; } cases[] = {
      {"normal", 10000, true}, {"outage", 330000, true}, {"stale", 10000, false}};
  for (auto& c : cases) {
    ups::Snapshot s;
    ups::simulate(s, c.ms);
    d.commOk = c.comm;
    StrSink a, b, p, h;
    ups::writeStatusJson(a, s, d);
    ups::writeFlatJson(b, s, d);
    ups::writePrometheus(p, s, d);
    ups::writeHealthJson(h, d);
    std::string t = c.tag;
    dump(dir, (t + "_status.json").c_str(), a.s);
    dump(dir, (t + "_flat.json").c_str(), b.s);
    dump(dir, (t + "_metrics.txt").c_str(), p.s);
    dump(dir, (t + "_health.json").c_str(), h.s);
    std::printf("%-7s status=%zuB flat=%zuB metrics=%zuB\n", c.tag, a.s.size(), b.s.size(),
                p.s.size());
  }

  // Empty snapshot must still render valid output
  ups::Snapshot empty;
  d.commOk = false;
  d.lastOkAgeS = -1;
  StrSink e, ep;
  ups::writeStatusJson(e, empty, d);
  ups::writePrometheus(ep, empty, d);
  dump(dir, "empty_status.json", e.s);
  dump(dir, "empty_metrics.txt", ep.s);
  return 0;
}
