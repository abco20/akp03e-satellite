#include "diagnostics.hpp"
#include "esp_http_server.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_log.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"
#include <cstdio>
#include <cstring>

namespace {
esp_err_t status(httpd_req_t* req) {
    esp_netif_ip_info_t ip{};
    esp_netif_get_ip_info(esp_netif_get_handle_from_ifkey("WIFI_STA_DEF"), &ip);
    diag::Event events[24];
    portENTER_CRITICAL(&diag::lock);
    const unsigned end = diag::count;
    memcpy(events, diag::history, sizeof(events));
    portEXIT_CRITICAL(&diag::lock);
    char line[384];
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    snprintf(line, sizeof(line),
        "AKP03E Satellite\nWi-Fi: " IPSTR "\nUSB: %s\nCompanion: %s\n"
        "Bitmaps received: %u\nEncoding failures: %u\nUSB images completed (incl. replay): %u\n"
        "Free heap: %u bytes\n\nRecent events (ms since boot)\n",
        IP2STR(&ip.ip), diag::usb.load(), diag::companion.load(),
        diag::received.load(), diag::failed.load(), diag::sent.load(),
        unsigned(esp_get_free_heap_size()));
    if (httpd_resp_sendstr_chunk(req, line) != ESP_OK) return ESP_FAIL;
    for (unsigned i = end > 24 ? end - 24 : 0; i < end; ++i) {
        const auto& event = events[i % 24];
        snprintf(line, sizeof(line), "%9u  %s\n", event.ms, event.message);
        if (httpd_resp_sendstr_chunk(req, line) != ESP_OK) return ESP_FAIL;
    }
    return httpd_resp_sendstr_chunk(req, nullptr);
}

#ifdef OTA_ENABLED
extern const uint8_t public_key[] asm("_binary_ota_public_pem_start");
uint8_t challenge[32];
esp_err_t nonce(httpd_req_t* req) {
    esp_fill_random(challenge, sizeof(challenge));
    httpd_resp_set_type(req, "application/octet-stream");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, reinterpret_cast<char*>(challenge), sizeof(challenge));
}

bool receive(httpd_req_t* req, uint8_t* data, size_t length) {
    while (length) {
        int n = httpd_req_recv(req, reinterpret_cast<char*>(data), length);
        if (n <= 0) return false;
        data += n;
        length -= n;
    }
    return true;
}

// Authenticate the expected digest before any flash erase. HTTP handlers run serially.
esp_err_t update(httpd_req_t* req) {
    const auto* part = esp_ota_get_next_update_partition(nullptr);
    uint8_t message[64], sig[72], len, hash[32];
    if (!part || req->content_len < 106 || !receive(req, &len, 1) ||
        len > sizeof(sig) || !receive(req, sig, len) || !receive(req, message + 32, 32))
        return ESP_FAIL;
    const size_t size = req->content_len - 33 - len;
    memcpy(message, challenge, 32);
    esp_fill_random(challenge, 32);
    mbedtls_pk_context key;
    mbedtls_pk_init(&key);
    bool valid = size <= part->size &&
        mbedtls_sha256(message, sizeof(message), hash, 0) == 0 &&
        mbedtls_pk_parse_public_key(&key, public_key, strlen(reinterpret_cast<const char*>(public_key)) + 1) == 0 &&
        mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, hash, 32, sig, len) == 0;
    mbedtls_pk_free(&key);
    if (!valid) {
        httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Signature rejected");
        return ESP_FAIL;
    }
    esp_ota_handle_t handle;
    if (esp_ota_begin(part, size, &handle) != ESP_OK) return ESP_FAIL;
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    valid = mbedtls_sha256_starts(&ctx, 0) == 0;
    uint8_t buf[1024];
    for (size_t left = size; valid && left;) {
        size_t n = left < sizeof(buf) ? left : sizeof(buf);
        valid = receive(req, buf, n) && mbedtls_sha256_update(&ctx, buf, n) == 0 &&
                esp_ota_write(handle, buf, n) == ESP_OK;
        left -= n;
    }
    valid = valid && mbedtls_sha256_finish(&ctx, hash) == 0 && !memcmp(hash, message + 32, 32);
    mbedtls_sha256_free(&ctx);
    if (!valid) {
        esp_ota_abort(handle);
        return ESP_FAIL;
    }
    if (esp_ota_end(handle) != ESP_OK || esp_ota_set_boot_partition(part) != ESP_OK)
        return ESP_FAIL;
    httpd_resp_sendstr(req, "OK");
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
    return ESP_OK;
}
#endif
}

void start_diagnostics() {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 10240;
    config.max_open_sockets = 3;
    config.lru_purge_enable = true;
    httpd_handle_t server;
    if (httpd_start(&server, &config) != ESP_OK) {
        ESP_LOGE("diag", "HTTP start failed");
        return;
    }
    httpd_uri_t route{};
    route.uri = "/";
    route.method = HTTP_GET;
    route.handler = status;
    ESP_ERROR_CHECK_WITHOUT_ABORT(httpd_register_uri_handler(server, &route));
#ifdef OTA_ENABLED
    esp_fill_random(challenge, sizeof(challenge));
    route.uri = "/nonce";
    route.handler = nonce;
    ESP_ERROR_CHECK_WITHOUT_ABORT(httpd_register_uri_handler(server, &route));
    route.uri = "/update";
    route.method = HTTP_POST;
    route.handler = update;
    ESP_ERROR_CHECK_WITHOUT_ABORT(httpd_register_uri_handler(server, &route));
#endif
    diag::record("HTTP started");
}
