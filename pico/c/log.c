/**
 * SVI-328 PicoROM
 * 
 * Copyright (c) 2025 Markus Rautopuro
 * 
 * Works only with Raspberry Pico 2 W.
 */

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "lwip/apps/http_client.h"

#define LOG_BUFFER_SIZE 8192

char log_buffer[LOG_BUFFER_SIZE];
size_t log_index = 0;

uint32_t boot_time_us = 0;

void log_message(const char *format, ...) {
    uint32_t elapsed_us = to_us_since_boot(get_absolute_time()) - boot_time_us;

    va_list args;
    char temp_buffer[256];
    char final_buffer[300];

    va_start(args, format);
    int len = vsnprintf(temp_buffer, sizeof(temp_buffer), format, args);
    va_end(args);

    if (len < 0) {
        return;
    }

    snprintf(final_buffer, sizeof(final_buffer), "[%012u] %s\n", elapsed_us, temp_buffer);

    len = strlen(final_buffer);
    if (log_index + len < LOG_BUFFER_SIZE - 1) {
        strcpy(&log_buffer[log_index], final_buffer);
        log_index += len;
    }
    printf("%s", final_buffer);
}

void flush_log_buffer(struct tcp_pcb *pcb) {
    if (!pcb || log_index == 0) {
        return;
    }

    // Non-blocking: send only what fits in the current TCP send buffer and keep
    // any remainder for the next flush. This must never sleep/spin, because it
    // runs inside the lwIP callback context and blocking there stalls the whole
    // stack (and can deadlock TCP when the peer's window is full).
    // FIXME: log_buffer is still shared with log_message() without locking.
    uint16_t snd_buf = tcp_sndbuf(pcb);
    size_t to_send = log_index < snd_buf ? log_index : snd_buf;
    if (to_send == 0) {
        return;
    }

    err_t write_err = tcp_write(pcb, log_buffer, to_send, TCP_WRITE_FLAG_COPY);
    if (write_err != ERR_OK) {
        log_message("tcp_write failed: %d", write_err);
        return;
    }
    tcp_output(pcb);

    // Shift any unsent remainder to the front for the next flush.
    size_t remaining = log_index - to_send;
    if (remaining > 0) {
        memmove(log_buffer, log_buffer + to_send, remaining);
    }
    log_index = remaining;
    memset(log_buffer + log_index, 0, LOG_BUFFER_SIZE - log_index);
}