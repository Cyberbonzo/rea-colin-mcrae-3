#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Speed is the slope of a rolling least-squares fit, sampled every render.
// Repeated car positions and variable display cadence no longer alternate
// between a short and a long step at the ends of a fixed interval.
struct LineMotion {
  struct Sample {
    double time;
    float x, z;
  };
  Sample history[64]{};
  int cursor = 0, size = 0;
  float speed = 0, dt = 0;
  double last = 0;
  bool reset = false;
  void sample(double now, float x, float z, bool paused) {
    dt = float(now - last);
    last = now;
    reset = false;
    if (paused) {
      size = 0;
      dt = 0;
      return;
    }
    if (dt <= 0 || dt > .25) {
      size = 0;
      dt = 0;
    }
    if (size) {
      auto s = history[(cursor + 63) % 64];
      if (std::hypot(x - s.x, z - s.z) > std::max(8.f, dt * 95.f)) {
        speed = 0;
        size = 0;
        reset = true;
      }
    }
    history[cursor] = {now, x, z};
    cursor = (cursor + 1) % 64;
    size = std::min(64, size + 1);
    double a = 0, b = 0, ax = 0, az = 0, bx = 0, bz = 0, span = 0;
    int n = 0;
    for (int i = 0; i < size; i++) {
      auto s = history[(cursor + 63 - i) % 64];
      double t = now - s.time;
      if (t > .215)
        break;
      span = t;
      n++;
      a += t;
      b += t * t;
      ax += x - s.x;
      az += z - s.z;
      bx += t * (x - s.x);
      bz += t * (z - s.z);
    }
    double det = n * b - a * a;
    if (span < .07 || det < 1e-8)
      return;
    float raw = std::hypot(n * bx - a * ax, n * bz - a * az) / det;
    if (raw >= 85.f)
      return;
    speed += (raw - speed) * (1.f - std::exp(-dt * 11.f));
  }
};
struct ArrowColor {
  unsigned int stamp = 0;
  int state = 0, pending = 0;
  float elapsed = 0, level = 0;
  static int band(float delta) {
    return delta > .5f ? 2 : delta > -4.f ? 1 : 0;
  }
  uint32_t update(float delta, float dt, unsigned int frame) {
    if (frame != stamp) {
      if (!stamp || frame != stamp + 1) {
        state = pending = band(delta);
        level = float(state);
        elapsed = 0;
      } else if (dt > 0) {
        // Separate engage/release thresholds. Keep urgent brake warnings fast,
        // require longer confirmation before showing green again.
        int next = state;
        if (delta > .5f)
          next = 2;
        else if (state == 2 && delta < -1.4f)
          next = 1;
        else if (state == 1 && delta < -5.2f)
          next = 0;
        else if (state == 0 && delta > -3.4f)
          next = 1;
        if (next != pending || next == state) {
          pending = next;
          elapsed = 0;
        }
        if (next != state) {
          elapsed += dt;
          float hold = next == 2      ? (delta > 2.f ? .0f : .065f)
                       : next > state ? .075f
                       : next == 1    ? .13f
                                      : .19f;
          if (elapsed >= hold) {
            state = next;
            elapsed = 0;
          }
        }
        float step = dt * (state == 2 ? 12.f : 7.f);
        level += std::clamp(state - level, -step, step);
      }
      stamp = frame;
    }
    return palette(level);
  }
  static uint32_t palette(float level) {
    const int colors[] = {0x38f580, 0xffcf26, 0xff4031};
    int i = level >= 1.f;
    float w = level - i;
    w = w * w * (3.f - 2.f * w);
    uint32_t c = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
      int x = (colors[i] >> shift) & 255, y = (colors[i + 1] >> shift) & 255;
      c |= uint32_t(x + (y - x) * w + .5f) << shift;
    }
    return c;
  }
};
