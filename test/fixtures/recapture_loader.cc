// SPDX-License-Identifier: MIT

// Plays a paused player through the fixture voice module and the fake
// libpulse: the server gives up on Discord's capture while the player is
// paused, and the fix has Discord capture it anew once it plays.

#include <dlfcn.h>

#include <pulse/def.h>
#include <pulse/subscribe.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

template <typename Fn>
Fn Resolve(void* handle, const char* name) {
  void* symbol = dlsym(handle, name);
  Fn function = nullptr;
  static_assert(sizeof(function) == sizeof(symbol));
  std::memcpy(&function, &symbol, sizeof(function));
  return function;
}

void IgnoreEvent(pa_context*, pa_subscription_event_type_t, std::uint32_t, void*) {}

constexpr std::uint32_t kPlayer = 7;
constexpr std::uint32_t kNotification = 9;
constexpr unsigned kNew = PA_SUBSCRIPTION_EVENT_SINK_INPUT | PA_SUBSCRIPTION_EVENT_NEW;
constexpr unsigned kChange = PA_SUBSCRIPTION_EVENT_SINK_INPUT | PA_SUBSCRIPTION_EVENT_CHANGE;
constexpr unsigned kRemove = PA_SUBSCRIPTION_EVENT_SINK_INPUT | PA_SUBSCRIPTION_EVENT_REMOVE;

}  // namespace

int main(int argc, char** argv) {
  const bool disabled = argc == 3 && std::strcmp(argv[2], "disabled") == 0;
  if (argc != 2 && !disabled) {
    std::fprintf(stderr, "usage: %s discord_voice.node [disabled]\n", argv[0]);
    return 2;
  }

  using RecaptureStatus = int (*)(std::uint64_t*, std::uint64_t*);
  const auto status = Resolve<RecaptureStatus>(RTLD_DEFAULT, "discord_soundshare_fix_recapture_status_v1");
  std::uint64_t recaptured = 0, failed = 0;
  if (!status || status(&recaptured, &failed) != (disabled ? 3 : 0)) return 30;

  void* module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (module == nullptr) {
    std::fprintf(stderr, "dlopen: %s\n", dlerror());
    return 3;
  }
  if (status(&recaptured, &failed) != (disabled ? 3 : 1)) return 31;

  // The fake libpulse came in with the module, as libpulse does with Discord's.
  void* pulse = dlopen("libpulse.so.0", RTLD_LAZY | RTLD_NOLOAD);
  if (pulse == nullptr) return 32;
  const auto context_at = Resolve<pa_context* (*)(int)>(pulse, "fake_context");
  const auto subscribe_callback =
      Resolve<pa_context_subscribe_cb_t (*)(pa_context*)>(pulse, "fake_subscribe_callback");
  const auto set_corked = Resolve<void (*)(std::uint32_t, int)>(pulse, "fake_set_corked");
  const auto emit = Resolve<void (*)(pa_context*, unsigned, std::uint32_t)>(pulse, "fake_emit");
  const auto set_capture_state = Resolve<int (*)(std::uint32_t, int)>(pulse, "fake_set_capture_state");
  const auto has_state_callback = Resolve<int (*)(std::uint32_t)>(pulse, "fake_capture_has_state_callback");
  const auto attach = Resolve<void (*)(pa_context*, std::uint32_t)>(module, "fixture_pulse_attach");
  const auto created = Resolve<int (*)()>(module, "fixture_pulse_created");
  const auto removed = Resolve<int (*)()>(module, "fixture_pulse_removed");
  if (!context_at || !subscribe_callback || !set_corked || !emit || !set_capture_state ||
      !has_state_callback || !attach || !created || !removed) {
    return 33;
  }

  // Any caller but the voice module reaches libpulse unchanged.
  using SetSubscribe = void (*)(pa_context*, pa_context_subscribe_cb_t, void*);
  const auto set_subscribe = Resolve<SetSubscribe>(RTLD_DEFAULT, "pa_context_set_subscribe_callback");
  pa_context* other = context_at(1);
  if (set_subscribe == nullptr) return 34;
  set_subscribe(other, &IgnoreEvent, nullptr);
  if (subscribe_callback(other) != &IgnoreEvent) return 35;

  // Sharing starts while the player is paused; its capture waits for it.
  pa_context* context = context_at(0);
  set_corked(kPlayer, 1);
  attach(context, kPlayer);
  if (created() != 1 || has_state_callback(kPlayer) != (disabled ? 0 : 1)) return 36;

  // The server gives up on the capture, and the player changes while paused.
  if (set_capture_state(kPlayer, PA_STREAM_FAILED) != 0) return 37;
  emit(context, kChange, kPlayer);
  if (created() != 1 || removed() != 0) return 38;

  // Once it plays, Discord drops the failed capture and makes a new one.
  set_corked(kPlayer, 0);
  emit(context, kChange, kPlayer);
  status(&recaptured, &failed);
  if (disabled) {
    if (created() != 1 || removed() != 0 || recaptured != 0 || failed != 0) return 39;
    dlclose(module);
    return 0;
  }
  if (created() != 2 || removed() != 1 || recaptured != 1 || failed != 1) return 40;
  emit(context, kChange, kPlayer);
  if (created() != 2 || removed() != 1) return 41;

  // A capture that starts clears the count; new captures that keep failing
  // while the player plays are given up after three.
  if (set_capture_state(kPlayer, PA_STREAM_READY) != 0) return 42;
  for (int round = 0; round < 4; ++round) {
    if (set_capture_state(kPlayer, PA_STREAM_FAILED) != 0) return 43;
    emit(context, kChange, kPlayer);
  }
  status(&recaptured, &failed);
  if (created() != 5 || removed() != 4 || recaptured != 4 || failed != 5) return 44;

  // A failed capture of a removed sink input is forgotten, and Discord does not
  // capture an index it has seen again.
  set_corked(kNotification, 1);
  emit(context, kNew, kNotification);
  if (created() != 6 || set_capture_state(kNotification, PA_STREAM_FAILED) != 0) return 45;
  emit(context, kRemove, kNotification);
  set_corked(kNotification, 0);
  emit(context, kChange, kNotification);
  status(&recaptured, &failed);
  if (created() != 6 || removed() != 5 || recaptured != 4 || failed != 6) return 46;

  dlclose(module);
  return 0;
}
