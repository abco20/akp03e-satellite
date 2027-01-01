#pragma once
#include <atomic>
#include <cstdint>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace diag {
inline std::atomic<unsigned> received{}, sent{}, failed{};
inline std::atomic<const char*> usb{"starting"}, companion{"waiting for Wi-Fi"};
struct Event { unsigned ms; const char* message; };
inline Event history[24]{};
inline unsigned count{};
inline portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

// Only static strings are retained. Never expose raw console or protocol data.
inline void record(const char* message) {
    const unsigned ms = xTaskGetTickCount() * portTICK_PERIOD_MS;
    portENTER_CRITICAL(&lock);
    history[count++ % 24] = {ms, message};
    portEXIT_CRITICAL(&lock);
}
inline void update(std::atomic<const char*>& state, const char* message) {
    if (state.exchange(message) != message) record(message);
}
}
