// SPDX-License-Identifier: MIT

// Stands in for libpulse.so.0 in the recapture test. There is no server: a
// query is answered before it returns, and the test drives stream states and
// subscription events through the fake_* functions.

#include <pulse/context.h>
#include <pulse/error.h>
#include <pulse/introspect.h>
#include <pulse/operation.h>
#include <pulse/stream.h>
#include <pulse/subscribe.h>

#include <cstdint>
#include <map>
#include <vector>

struct pa_context {
  pa_context_subscribe_cb_t subscribe_callback = nullptr;
  void* subscribe_userdata = nullptr;
};

struct pa_stream {
  pa_context* context = nullptr;
  std::uint32_t monitor = PA_INVALID_INDEX;
  pa_stream_state_t state = PA_STREAM_UNCONNECTED;
  pa_stream_notify_cb_t state_callback = nullptr;
  void* state_userdata = nullptr;
};

struct pa_operation {
  int unused = 0;
};

namespace {

pa_context g_contexts[2];
pa_operation g_operation;
std::vector<pa_stream*> g_streams;
std::map<std::uint32_t, int> g_corked;

#define FAKE_EXPORT extern "C" __attribute__((visibility("default")))

void SetState(pa_stream* stream, pa_stream_state_t state) {
  stream->state = state;
  if (stream->state_callback != nullptr) stream->state_callback(stream, stream->state_userdata);
}

// The newest capture of |sink_input|.
pa_stream* Capture(std::uint32_t sink_input) {
  for (auto stream = g_streams.rbegin(); stream != g_streams.rend(); ++stream) {
    if ((*stream)->monitor == sink_input) return *stream;
  }
  return nullptr;
}

}  // namespace

FAKE_EXPORT pa_context* fake_context(int index) { return &g_contexts[index]; }

FAKE_EXPORT pa_context_subscribe_cb_t fake_subscribe_callback(pa_context* context) {
  return context->subscribe_callback;
}

FAKE_EXPORT void fake_set_corked(std::uint32_t sink_input, int corked) { g_corked[sink_input] = corked; }

FAKE_EXPORT void fake_emit(pa_context* context, unsigned type, std::uint32_t sink_input) {
  if (context->subscribe_callback == nullptr) return;
  context->subscribe_callback(context, static_cast<pa_subscription_event_type_t>(type), sink_input,
                              context->subscribe_userdata);
}

// Moves the newest capture of |sink_input| to |state|; 0 when there is one.
FAKE_EXPORT int fake_set_capture_state(std::uint32_t sink_input, int state) {
  pa_stream* stream = Capture(sink_input);
  if (stream == nullptr) return 1;
  SetState(stream, static_cast<pa_stream_state_t>(state));
  return 0;
}

FAKE_EXPORT int fake_capture_has_state_callback(std::uint32_t sink_input) {
  pa_stream* stream = Capture(sink_input);
  return stream != nullptr && stream->state_callback != nullptr;
}

FAKE_EXPORT void pa_context_set_subscribe_callback(pa_context* context, pa_context_subscribe_cb_t callback,
                                                   void* userdata) {
  context->subscribe_callback = callback;
  context->subscribe_userdata = userdata;
}

FAKE_EXPORT pa_operation* pa_context_get_sink_input_info(pa_context* context, std::uint32_t index,
                                                         pa_sink_input_info_cb_t callback, void* userdata) {
  pa_sink_input_info info{};
  info.index = index;
  info.corked = g_corked[index];
  callback(context, &info, 0, userdata);
  callback(context, nullptr, 1, userdata);
  return &g_operation;
}

FAKE_EXPORT int pa_context_errno(const pa_context*) { return PA_ERR_TIMEOUT; }

FAKE_EXPORT const char* pa_strerror(int) { return "Timeout"; }

FAKE_EXPORT void pa_operation_unref(pa_operation*) {}

FAKE_EXPORT pa_stream* pa_stream_new(pa_context* context, const char*, const pa_sample_spec*,
                                     const pa_channel_map*) {
  auto* stream = new pa_stream;
  stream->context = context;
  g_streams.push_back(stream);
  return stream;
}

FAKE_EXPORT int pa_stream_set_monitor_stream(pa_stream* stream, std::uint32_t sink_input) {
  stream->monitor = sink_input;
  return 0;
}

FAKE_EXPORT std::uint32_t pa_stream_get_monitor_stream(const pa_stream* stream) { return stream->monitor; }

FAKE_EXPORT pa_context* pa_stream_get_context(const pa_stream* stream) { return stream->context; }

FAKE_EXPORT pa_stream_state_t pa_stream_get_state(const pa_stream* stream) { return stream->state; }

FAKE_EXPORT void pa_stream_set_state_callback(pa_stream* stream, pa_stream_notify_cb_t callback, void* userdata) {
  stream->state_callback = callback;
  stream->state_userdata = userdata;
}

FAKE_EXPORT int pa_stream_connect_record(pa_stream* stream, const char*, const pa_buffer_attr*, pa_stream_flags_t) {
  SetState(stream, PA_STREAM_CREATING);
  return 0;
}

// Like libpulse, a stream that failed cannot be disconnected.
FAKE_EXPORT int pa_stream_disconnect(pa_stream* stream) {
  if (stream->state != PA_STREAM_CREATING && stream->state != PA_STREAM_READY) return -PA_ERR_BADSTATE;
  SetState(stream, PA_STREAM_TERMINATED);
  return 0;
}
