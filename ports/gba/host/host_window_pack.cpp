// gbarecomp's window class on top of native/pack.h (takes the place of its src/runtime/host_window.cpp).
#include "host_window.h"
#include "color_lut.h"
#include "game.h"
#include "pack.h"
#include <algorithm>
#include <memory>
#include <vector>

namespace gbarecomp {
namespace {
struct Backend {
    int w, h, speed = 1, frame = 0;
    bool audio = true, paused = false;
    std::unique_ptr<runtime::ColorLut> lut;
    std::vector<uint8_t> graded;
    std::vector<uint32_t> argb;
    std::vector<int16_t> stereo;
};
Backend *of(void *p) { return (Backend *)p; }

// The game's pace. The engine's own (off: --uncapped) never makes up for a late frame, and each one leaves the sound
// short; here the next ones catch up, unless it is a real stop.
void pace() {
    static double next;
    double t = pack::now();
    next += 280896 / 16777216.;
    if (t > next + .07 || t < next - .07)
        next = t;
    else
        pack::sleep_ms((int)((next - t) * 1000));
}
}

HostWindow::HostWindow() = default;
HostWindow::~HostWindow() { close(); }
bool HostWindow::is_available() { return true; }
void HostWindow::report_graphics_error(const char *reason) { pack::log("graphics: %s", reason); }
bool HostWindow::open(int, int w, int h, const char *, const char *screen, bool, bool, bool, bool, int) {
    close();
    auto b = new Backend{w, h};
    runtime::ColorSettings c;
    if (screen)
        runtime::screen_kind_from_name(screen, c.screen);
    b->lut = std::make_unique<runtime::ColorLut>(c);
    impl_ = b;
    return open_ = true;
}
void HostWindow::close() {
    delete of(impl_);
    impl_ = nullptr, open_ = false;
}
void HostWindow::set_title(const char *) {}
bool HostWindow::set_surface_size(int w, int h) {
    if (!impl_ || w < 1 || h < 1)
        return false;
    of(impl_)->w = w, of(impl_)->h = h;
    return true;
}
bool HostWindow::drawable_size(int *w, int *h) const {
    return impl_ && pack::gl_acquire(w, h);
}

void HostWindow::present(const uint8_t *rgb) {
    if (impl_)
        present(rgb, of(impl_)->w, of(impl_)->h);
}
void HostWindow::present(const uint8_t *rgb, unsigned w, unsigned h) {
    if (!impl_ || !rgb || !w || !h)
        return;
    pace();
    auto &b = *of(impl_);
    size_t n = size_t(w) * h;
    if (!b.lut->is_passthrough()) {
        b.graded.resize(n * 3);
        b.lut->map_rgb888(rgb, b.graded.data(), w, h);
        rgb = b.graded.data();
    }
    b.argb.resize(n);
    for (size_t i = 0; i < n; i++, rgb += 3)
        b.argb[i] = 0xff000000u | rgb[0] << 16 | rgb[1] << 8 | rgb[2];
    int ow, oh;
    pack::Rect r = pack::frame(b.w, b.h, &ow, &oh);
    pack::picture(b.argb.data(), w * 4, w, h, r);
    pack::present();
}
bool HostWindow::hd_jobs_available() { return false; }
bool HostWindow::present_hd(const gba::GbaHighResolutionFrame::DrawFrame &) { return false; }
bool HostWindow::readback_hd(std::vector<uint8_t> &, unsigned &, unsigned &) { return false; }

void HostWindow::push_audio_samples(const int16_t *s, std::size_t n) { push_audio_block(s, n, 65536); }
void HostWindow::push_audio_block(const int16_t *s, std::size_t n, uint32_t rate) {
    if (!impl_ || !s)
        return;
    auto &v = of(impl_)->stereo;
    v.resize(n * 2);
    for (size_t i = 0; i < n; i++)
        v[i * 2] = v[i * 2 + 1] = s[i];
    push_audio_stereo_block(v.data(), n, rate);
}
void HostWindow::push_audio_stereo_block(const int16_t *s, std::size_t n, uint32_t rate) {
    if (!impl_ || !s || !n || !rate || !of(impl_)->audio)
        return;
    // the game's clock and the device's differ a little: the rate given follows the queue
    const int want = 3600; // 75 ms at 48 kHz
    int have = pack::audio_queued();
    if (have > want * 3) // e.g. after a stall
        return;
    if (have == 0) {
        static const int16_t none[2400 * 2] = {};
        pack::audio(none, 2400, 48000);
        have = 2400;
    }
    if (have > 0)
        rate = uint32_t(rate * (1 + .005 * std::clamp((have - want) / double(want), -1., 1.)));
    pack::audio(s, (int)n, (int)rate);
}
void HostWindow::reset_audio() {}

HostWindow::Events HostWindow::pump() {
    Events e;
    if (!impl_)
        return e;
    auto &b = *of(impl_);
    auto &s = pack::settings;
    if (s.paused && !b.paused && !s.quit) { // the runtime keeps the save and a state now: Android may end us at any time
        e.enter_background = b.paused = true;
        return e;
    }
    b.paused = false;
    int k = pack::input(&b.speed);
    if (k < 0 || s.reset)
        e.quit = true;
    else
        e.keyinput = uint16_t(~k & 0x3ff);
    if (!game_boot_keys.empty() && b.frame <= game_boot_keys.back().frame) {
        for (auto &p : game_boot_keys)
            if (p.frame <= b.frame)
                e.keyinput = uint16_t(~p.keys & 0x3ff);
        b.frame++;
    }
    e.fast_forward = b.speed > 1;
    e.save_slot = s.save_state, e.load_slot = s.load_state;
    if (e.load_slot)
        b.frame = 1 << 30;
    s.save_state = s.load_state = 0;
    return e;
}
void HostWindow::service_events() {}
int HostWindow::fast_forward_multiplier() const { return impl_ ? std::clamp(of(impl_)->speed, 2, 10) : 2; }
bool HostWindow::assist_tools_enabled() const { return true; }

// The launcher owns the volume, the scale, the filters and the touch buttons.
void HostWindow::load_input_config(const char *, bool, int, const char *, const char *) {}
void HostWindow::set_fullscreen(int) {}
int HostWindow::fullscreen() const { return 1; }
void HostWindow::adjust_scale(int) {}
void HostWindow::set_volume(int) {}
int HostWindow::volume() const { return 100; }
int HostWindow::window_scale() const { return 1; }
void HostWindow::set_linear_filter(bool) {}
bool HostWindow::linear_filter() const { return false; }
void HostWindow::set_integer_scale(bool) {}
bool HostWindow::integer_scale() const { return false; }
void HostWindow::set_scanlines(bool, int) {}
bool HostWindow::scanlines() const { return false; }
int HostWindow::scanline_strength() const { return 35; }
bool HostWindow::saved_audio_enhanced(bool &) const { return false; }
void HostWindow::save_audio_enhanced(bool) {}
void HostWindow::set_audio_enabled(bool on) {
    if (impl_)
        of(impl_)->audio = on;
}
bool HostWindow::audio_enabled() const { return impl_ && of(impl_)->audio; }
void HostWindow::set_resize_driven_view(bool) {}
void HostWindow::configure_touch(bool, std::uint32_t, int, bool) {}
void HostWindow::set_touch_config_dir(const char *) {}
bool HostWindow::touch_controls_available() const { return false; }
bool HostWindow::touch_pad_visible() const { return false; }
void HostWindow::set_touch_pad_visible(bool) {}
void HostWindow::set_view_margins(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) {}
void HostWindow::set_host_overlay(void (*)(HostOverlay *)) {}
float HostWindow::px_per_mm() const { return 12; }
void HostWindow::set_presentation_anchor_top(bool) {}
void HostWindow::set_camera_view(int, int, int, int) {}
void HostWindow::set_scene_presentation(bool, bool) {}
bool HostWindow::wait_for_foreground() { // false: left from the pause menu, the next start goes on from there
    int speed;
    return pack::input(&speed) >= 0;
}
void HostWindow::haptic_pulse(int, float) {}
void HostWindow::set_fps_readout(bool) {}
bool HostWindow::fps_readout() const { return false; }
void host_haptic_pulse(int, float) {}
void host_request_settings_menu() {}
}
