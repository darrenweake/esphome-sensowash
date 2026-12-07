#pragma once
#include "esphome/core/defines.h"
#ifdef USE_ESP32
#include <string>
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"  // Mutex / LockGuard
#include "esphome/components/web_server_base/web_server_base.h"

namespace esphome {
namespace web_dashboard {

// Device Log ring — DEEP history (10 000 lines) living in PSRAM, architected so the deep
// buffer never costs the internal heap. PSRAM here is in CAPS_ALLOC mode, so the ring is the ONLY
// thing that touches it (via heap_caps in setup); operator new / std::string stay in internal RAM.
// Fixed-width slots, filled by the logger callback under log_lock_. /syslog NEVER copies or dumps
// the whole ring: it scans it IN PLACE and serialises only a small, bounded, filtered PAGE
// (default 60 lines) into a pre-reserved buffer — so the response is ~11 KB no matter how deep the
// history, and a no-filter tail scan stops after 60 matching lines. This is what keeps the internal
// heap from fragmenting (a per-request whole-ring copy + growing JSON string crashed the board).
static const uint32_t LOG_LINES = 10000;    // deep ring in PSRAM (~1.6 MB); read in place, paged out
static const uint16_t LOG_LINE_LEN = 160;   // chars incl NUL (timestamp + line body)
static const uint16_t LOG_PAGE_MAX = 200;   // hard cap on lines returned per /syslog request
struct LogRing {
  char lines[LOG_LINES][LOG_LINE_LEN];
  uint8_t lvl[LOG_LINES];
  uint32_t head;   // next write slot
  uint32_t count;  // valid lines (<= LOG_LINES)
  uint32_t total;  // total ever written (sequence base)
};

// AsyncWebHandler that serves the custom dashboard HTML at "/" (and /index.html).
// Registered ahead of the web_server component (higher setup priority) so it wins
// the root path while web_server keeps the REST API and /events SSE endpoints.
class DashboardHandler : public AsyncWebHandler {
 public:
  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;
  bool isRequestHandlerTrivial() const override { return true; }
};

class WebDashboard : public Component {
 public:
  explicit WebDashboard(web_server_base::WebServerBase *base) : base_(base) {}
  void setup() override;
  void dump_config() override;
  // Run before web_server (WIFI - 1) so our root handler is registered first.
  float get_setup_priority() const override { return setup_priority::WIFI; }

  // Paged, filtered slice of the ring for /syslog — NEVER the whole ring. Scans the PSRAM ring in
  // place under log_lock_ and serialises only up to `n` (<= LOG_PAGE_MAX) matching lines, oldest
  // first, directly into a pre-reserved buffer. `before` pages backwards (0 = newest tail); `q`
  // (case-insensitive substring), `src` (HA|Web UI|System|Toilet) and `maxlvl` filter over the
  // FULL history so search reaches all 10 000 lines while the response stays small.
  std::string get_logs_json(uint32_t before, uint16_t n, const char *q, const char *src, uint8_t maxlvl);
  // Logger callback (any task): format the line and memcpy it into the ring under log_lock_.
  void add_log_line_(uint8_t level, const char *tag, const char *message);
  // Flash "app slot" figures, computed ONCE at setup() (see setup()); /resources reads these cached
  // values so it never does a per-request flash read. 0 until setup() has run / if the read failed.
  uint32_t app_used() const { return app_used_; }   // running app image size (bytes)
  uint32_t app_slot() const { return app_slot_; }   // running app partition size (bytes)

 protected:
  web_server_base::WebServerBase *base_;
  LogRing *logs_{nullptr};
  Mutex log_lock_;
  uint32_t app_used_{0};
  uint32_t app_slot_{0};
};

// Single-instance pointer so the per-request DashboardHandler can reach the ring.
extern WebDashboard *global_web_dashboard;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

}  // namespace web_dashboard
}  // namespace esphome
#endif  // USE_ESP32
