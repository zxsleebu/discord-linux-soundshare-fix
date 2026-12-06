// SPDX-License-Identifier: MIT

#include <pulse/context.h>
#include <pulse/introspect.h>
#include <pulse/stream.h>
#include <pulse/subscribe.h>

#include <cstdint>

namespace discord::media {

class LocalUser {
 public:
  __attribute__((noinline)) void SignalOnSoundshare(bool success) {
    if (success) ++successful_starts_;
  }

  int successful_starts() const { return successful_starts_; }

 private:
  int successful_starts_ = 0;
};

}  // namespace discord::media

extern "C" __attribute__((visibility("default"))) int fixture_signal(int success) {
  static discord::media::LocalUser user;
  user.SignalOnSoundshare(success != 0);
  return user.successful_starts();
}

// Stands in for libpulse: the stream key 0xC0C0 is corked on the client side.
extern "C" __attribute__((visibility("hidden"))) int fixture_pa_stream_is_corked(void* stream) {
  return stream == reinterpret_cast<void*>(0xC0C0) ? 1 : 0;
}

// PulseAudioController::ReadAvailable() exactly as compiled in Discord Stable
// 1.0.164, except that its pa_stream_is_corked call targets the stub above.
asm(R"(
    .pushsection .text
    .p2align 4
    .globl _ZN7discord5media10soundshare20PulseAudioController13ReadAvailableEv
    .hidden _ZN7discord5media10soundshare20PulseAudioController13ReadAvailableEv
    .type _ZN7discord5media10soundshare20PulseAudioController13ReadAvailableEv, @function
_ZN7discord5media10soundshare20PulseAudioController13ReadAvailableEv:
    .byte 0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x50, 0x4C
    .byte 0x8B, 0xBF, 0x20, 0xF1, 0x02, 0x00, 0x4D, 0x85, 0xFF, 0x0F, 0x84, 0xA4
    .byte 0x00, 0x00, 0x00, 0x49, 0x89, 0xFE, 0x4C, 0x8B, 0xA7, 0x10, 0xF1, 0x02
    .byte 0x00, 0x4C, 0x8D, 0xAF, 0x18, 0xF1, 0x02, 0x00, 0xBB, 0x40, 0x42, 0x0F
    .byte 0x00, 0x31, 0xED, 0x4D, 0x39, 0xEC, 0x75, 0x20, 0x4C, 0x39, 0xFD, 0xB8
    .byte 0x00, 0x00, 0x00, 0x00, 0x0F, 0x44, 0xD8, 0xE9, 0x79, 0x00, 0x00, 0x00
    .byte 0x0F, 0x1F, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00, 0x49, 0x89, 0xC4, 0x4C
    .byte 0x39, 0xE8, 0x74, 0xE0, 0x49, 0x8B, 0x44, 0x24, 0x28, 0x83, 0x78, 0x0C
    .byte 0x00, 0x75, 0x0C, 0x48, 0x8B, 0x38
    call fixture_pa_stream_is_corked
    .byte 0x85, 0xC0, 0x74, 0x30, 0x48, 0xFF, 0xC5, 0x49, 0x8B, 0x4C, 0x24, 0x08
    .byte 0x48, 0x85, 0xC9, 0x74, 0x14, 0x0F, 0x1F, 0x40, 0x00, 0x48, 0x89, 0xC8
    .byte 0x48, 0x8B, 0x09, 0x48, 0x85, 0xC9, 0x75, 0xF5, 0xEB, 0xC3, 0x0F, 0x1F
    .byte 0x00, 0x49, 0x8B, 0x44, 0x24, 0x10, 0x4C, 0x39, 0x20, 0x49, 0x89, 0xC4
    .byte 0x75, 0xF3, 0xEB, 0xB1, 0x49, 0x8B, 0x44, 0x24, 0x28, 0x8B, 0x40, 0x10
    .byte 0x41, 0x8B, 0x8E, 0x08, 0xF1, 0x02, 0x00, 0x29, 0xC8, 0x48, 0x01, 0xC0
    .byte 0x89, 0xD9, 0x48, 0x39, 0xC8, 0x0F, 0x43, 0xC3, 0x89, 0xC3, 0xEB, 0xB3
    .byte 0x31, 0xDB, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x08, 0x5B, 0x41, 0x5C, 0x41
    .byte 0x5D, 0x41, 0x5E, 0x41, 0x5F, 0x5D, 0xC3
    .size _ZN7discord5media10soundshare20PulseAudioController13ReadAvailableEv, . - _ZN7discord5media10soundshare20PulseAudioController13ReadAvailableEv
    .popsection
)");

extern "C" std::uint64_t FixtureReadAvailable(void* controller) __asm__(
    "_ZN7discord5media10soundshare20PulseAudioController13ReadAvailableEv");

extern "C" __attribute__((visibility("default"))) std::uint64_t fixture_read_available(void* controller) {
  return FixtureReadAvailable(controller);
}

// PulseAudioController as in Discord 1.0.164-1.0.172, under the same symbols:
// OnPulseAudioEvent gets the controller as userdata, SinkIdentified captures a
// sink input only the first time it sees its index since sharing started, and
// OnSinkDeleted drops a capture even when its disconnect fails. It sets no
// stream state callback. Plain arrays, since std::map would make this module
// impossible to unload.
namespace discord::media::soundshare {

constexpr unsigned int kSinkInputs = 16;

class PulseAudioController {
 public:
  void Attach(pa_context* context, unsigned int sink_input);
  static void OnPulseAudioEvent(pa_context* context, pa_subscription_event_type_t type, unsigned int index,
                                void* userdata);
  static void OnSinkInputInfo(pa_context* context, const pa_sink_input_info* info, int eol, void* userdata);
  void SinkIdentified(const pa_sink_input_info* info);
  void MonitorSinkInput(const pa_sink_input_info* info);
  void OnSinkDeleted(unsigned int index);

  int created = 0;
  int removed = 0;

 private:
  pa_context* context_ = nullptr;
  bool seen_[kSinkInputs] = {};
  pa_stream* captures_[kSinkInputs] = {};
};

void PulseAudioController::Attach(pa_context* context, unsigned int sink_input) {
  context_ = context;
  pa_context_set_subscribe_callback(context, &PulseAudioController::OnPulseAudioEvent, this);
  pa_operation_unref(pa_context_get_sink_input_info(context, sink_input, &OnSinkInputInfo, this));
}

void PulseAudioController::OnPulseAudioEvent(pa_context* context, pa_subscription_event_type_t type,
                                             unsigned int index, void* userdata) {
  auto* controller = static_cast<PulseAudioController*>(userdata);
  if ((type & PA_SUBSCRIPTION_EVENT_FACILITY_MASK) != PA_SUBSCRIPTION_EVENT_SINK_INPUT) return;
  if ((type & PA_SUBSCRIPTION_EVENT_TYPE_MASK) == PA_SUBSCRIPTION_EVENT_REMOVE) {
    controller->OnSinkDeleted(index);
    return;
  }
  pa_operation_unref(pa_context_get_sink_input_info(context, index, &OnSinkInputInfo, controller));
}

void PulseAudioController::OnSinkInputInfo(pa_context*, const pa_sink_input_info* info, int eol, void* userdata) {
  if (eol == 0 && info != nullptr) static_cast<PulseAudioController*>(userdata)->SinkIdentified(info);
}

void PulseAudioController::SinkIdentified(const pa_sink_input_info* info) {
  if (info->index >= kSinkInputs || seen_[info->index]) return;
  seen_[info->index] = true;
  MonitorSinkInput(info);
}

void PulseAudioController::MonitorSinkInput(const pa_sink_input_info* info) {
  if (info->index >= kSinkInputs || captures_[info->index] != nullptr) return;
  const pa_sample_spec spec{PA_SAMPLE_S16LE, 48000, 2};
  pa_stream* stream = pa_stream_new(context_, "discord_capture", &spec, nullptr);
  pa_stream_set_monitor_stream(stream, info->index);
  pa_stream_connect_record(stream, nullptr, nullptr, PA_STREAM_NOFLAGS);
  captures_[info->index] = stream;
  ++created;
}

void PulseAudioController::OnSinkDeleted(unsigned int index) {
  if (index >= kSinkInputs || captures_[index] == nullptr) return;
  pa_stream_disconnect(captures_[index]);
  captures_[index] = nullptr;
  ++removed;
}

}  // namespace discord::media::soundshare

namespace {
discord::media::soundshare::PulseAudioController g_controller;
}  // namespace

// Starts sharing every sink input on |context|, which captures |sink_input|.
extern "C" __attribute__((visibility("default"))) void fixture_pulse_attach(pa_context* context,
                                                                          std::uint32_t sink_input) {
  g_controller.Attach(context, sink_input);
}

extern "C" __attribute__((visibility("default"))) int fixture_pulse_created() { return g_controller.created; }

extern "C" __attribute__((visibility("default"))) int fixture_pulse_removed() { return g_controller.removed; }
