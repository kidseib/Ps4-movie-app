#include "player_server.h"

#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
// FreeBSD socket option omitted by the OpenOrbis v0.5.4 headers.
#ifndef SO_NOSIGPIPE
#define SO_NOSIGPIPE 0x0800
#endif

static int listener = -1;
static int client = -1;
static unsigned ticks;
static char request[4096];
static size_t received;
static char response[16384];
static size_t length;
static size_t sent;

static void close_client(void) {
    if (client >= 0) close(client);
    client = -1;
    received = sent = length = ticks = 0;
}

int player_server_start(void) {
    listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) return -1;

    int enabled = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled));
    struct sockaddr_in address = {0};
    address.sin_len = sizeof(address);
    address.sin_family = AF_INET;
    address.sin_port = htons(18764);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (fcntl(listener, F_SETFL, O_NONBLOCK) < 0 ||
        bind(listener, (struct sockaddr *)&address, sizeof(address)) < 0 ||
        listen(listener, 4) < 0) {
        player_server_stop();
        return -1;
    }
    return 0;
}

static void prepare_response(void) {
    char page[8192];
    size_t size = 0;
    const char *status = "404 Not Found";
    if (!strncmp(request, "GET /player HTTP/", 17)) {
        FILE *file = fopen("/app0/assets/player.html", "rb");
        if (file) {
            size = fread(page, 1, sizeof(page), file);
            fclose(file);
        }
        status = size && size < sizeof(page) ? "200 OK" : "500 Internal Server Error";
        if (size == sizeof(page)) size = 0;
    }
    int header = snprintf(response, sizeof(response),
        "HTTP/1.1 %s\r\nContent-Type: text/html; charset=utf-8\r\n"
        "Content-Length: %zu\r\nCache-Control: no-store\r\n"
        "X-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n", status, size);
    memcpy(response + header, page, size);
    length = (size_t)header + size;
}

void player_server_poll(void) {
    if (listener < 0) return;
    if (client < 0) {
        client = accept(listener, NULL, NULL);
        if (client < 0) return;
        int enabled = 1;
        if (fcntl(client, F_SETFL, O_NONBLOCK) < 0 ||
            setsockopt(client, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled)) < 0) {
            close_client();
            return;
        }
    }
    if (++ticks > 180) {
        close_client();
        return;
    }
    if (!length) {
        ssize_t count = recv(client, request + received, sizeof(request) - received - 1, 0);
        if (!count) {
            close_client();
            return;
        }
        if (count < 0) return;
        received += (size_t)count;
        request[received] = '\0';
        if (strstr(request, "\r\n\r\n")) prepare_response();
        else if (received == sizeof(request) - 1) close_client();
    }
    if (length) {
        ssize_t count = send(client, response + sent, length - sent, 0);
        if (count <= 0) return;
        sent += (size_t)count;
        if (sent == length) close_client();
    }
}

void player_server_stop(void) {
    close_client();
    if (listener >= 0) close(listener);
    listener = -1;
}
