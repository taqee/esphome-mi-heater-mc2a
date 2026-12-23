#include "../components/mi_heater_mc2a/heater_logic.h"
#include <cstdio>
#include <cstdlib>
using esphome::mi_heater_mc2a::HeaterLogic;

#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

struct Sim {
  HeaterLogic logic;
  uint32_t now;
  bool on{true}, sensor{true}, feedback{true};
  float temp, target, room{NAN};
  uint32_t temp_ms, fb_ms;
  explicit Sim(float t, float tg = 22, uint32_t start = 100000)
      : now(start), temp(t), target(tg), temp_ms(start), fb_ms(start) {}
  int step(int seconds = 1) {
    int w = 0;
    for (int i = 0; i < seconds; i++) {
      now += 1000;
      if (sensor) temp_ms = now;
      if (feedback) fb_ms = now;
      w = logic.update({now, on, target, temp, room, temp_ms, fb_ms});
      CHECK(w == 0 || w == 900 || w == 1300 || w == 2200);
    }
    return w;
  }
};

int main() {
  { Sim s(15); s.on = false; CHECK(s.step(600) == 0); CHECK(!s.logic.fault()); }
  { Sim s(15); CHECK(s.step() == 2200); s.on = false; CHECK(s.step() == 0); }        // off is immediate
  { Sim s(20.8f); CHECK(s.step() == 1300); }
  { Sim s(21.7f); CHECK(s.step() == 900); }                                          // starts inside the band
  { Sim s(22.2f); CHECK(s.step() == 0); s.temp = 21.8f; CHECK(s.step() == 0); s.temp = 21.4f; CHECK(s.step() == 900); }
  { Sim s(15); s.step(); s.temp = 22.4f; CHECK(s.step(60) == 900); s.temp = 22.5f; CHECK(s.step() == 0); }
  { Sim s(15); s.step(); s.temp = 21.5f; CHECK(s.step(20) == 2200); CHECK(s.step(20) == 900); }  // stage hold
  { Sim s(15); s.step(); s.temp = 25; CHECK(s.step() == 0); s.temp = 15; CHECK(s.step(20) == 0); CHECK(s.step(20) == 2200); }
  { Sim s(15); s.step(); s.temp = NAN; CHECK(s.step() == 0); }                       // broken sensor
  { Sim s(15); s.step(); s.sensor = false; CHECK(s.step(30) == 2200); CHECK(s.step(2) == 0); }  // stuck sensor
  { Sim s(15); s.step(); s.target = NAN; CHECK(s.step() == 0); }
  { Sim s(41, 60); CHECK(s.step(5) == 0); }                                          // room limit beats target
  { Sim s(24.5f, 24); s.room = 21.75f; CHECK(s.step() == 2200); s.room = 24.5f; CHECK(s.step() == 0); }  // room sensor wins
  { Sim s(24.5f, 24); s.room = 21.75f; s.step(); s.room = NAN; CHECK(s.step() == 0); }                   // lost: own sensor
  { Sim s(24, 24); s.room = 10; CHECK(s.step() == 2200); s.temp = 29.5f; CHECK(s.step() == 0); }         // frozen room sensor
  { Sim s(15); s.room = 15; s.step(); s.temp = NAN; CHECK(s.step() == 0); }                              // own sensor still required
  { Sim s(41, 60); s.room = 15; CHECK(s.step(5) == 0); }                                                 // and still limits
  {                                                                                  // no heating without feedback
    Sim s(15); s.feedback = false; s.fb_ms = 0;
    CHECK(s.step(30) == 0); CHECK(!s.logic.fault());
    CHECK(s.step(2) == 0); CHECK(s.logic.fault());
  }
  { Sim s(15); s.fb_ms = s.now - 10000; s.feedback = false; CHECK(s.step() == 0); s.feedback = true; CHECK(s.step() == 2200); }
  {                                                                                  // only the mains frequency counts
    using esphome::mi_heater_mc2a::feedback_valid;
    CHECK(feedback_valid(6000)); CHECK(feedback_valid(7200));
    CHECK(!feedback_valid(0)); CHECK(!feedback_valid(30)); CHECK(!feedback_valid(155880)); CHECK(!feedback_valid(NAN));
  }
  {                                                                                  // feedback lost
    Sim s(15); s.step(); s.feedback = false;
    CHECK(s.step(30) == 2200); CHECK(!s.logic.fault());
    CHECK(s.step(1) == 0); CHECK(s.logic.fault());
    s.feedback = true; CHECK(s.step(600) == 0);                                      // stays locked
    s.on = false; s.step(); s.on = true; CHECK(s.step(60) == 0);                     // off/on does not clear it
    s.on = false; s.step(); s.logic.reset_fault(); CHECK(s.step() == 0);
    s.on = true; CHECK(s.step() == 2200);
  }
  {                                                                                  // idle at target still watches feedback
    Sim s(23); s.feedback = false; s.step(32); CHECK(s.logic.fault());
  }
  {                                                                                  // old feedback time must not trip at switch-on
    Sim s(15); s.on = false; s.feedback = false; s.step(600); s.on = true; s.step(); CHECK(!s.logic.fault());
  }
  { Sim s(15, 22, 0xFFFFFFFFu - 20000); CHECK(s.step(120) == 2200); CHECK(!s.logic.fault()); }  // millis() rollover
  std::puts("all logic tests passed");
}
