#include "socket_server.h"

#include "hwmoniter.h"
#include "toJson.h"

#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

enum {
    LISTEN_BACKLOG = 10,
    SAMPLE_INTERVAL_MS = 1000,
    REQUEST_BUFFER_SIZE = 2048,
    SEND_TIMEOUT_SECONDS = 1
};

static volatile sig_atomic_t stop_requested;

static void request_stop(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

static int open_listener(void)
{
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener == -1)
        return -1;

    int reuse = 1;
    struct sockaddr_in address = {
        .sin_family = AF_INET,
        .sin_port = htons(SERVER_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY)
    };
    if (setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) == -1 ||
        bind(listener, (struct sockaddr *)&address, sizeof(address)) == -1 ||
        listen(listener, LISTEN_BACKLOG) == -1) {
        int error = errno;
        close(listener);
        errno = error;
        return -1;
    }
    return listener;
}

static int send_snapshot(int client, const HwInfo *hw)
{
    struct json_object *snapshot = hw_to_json(hw);
    if (!snapshot)
        return -1;

    const char *data = json_object_to_json_string(snapshot);
    if (!data) {
        json_object_put(snapshot);
        return -1;
    }
    size_t remaining = strlen(data) + 1;
    while (remaining && !stop_requested) {
        ssize_t sent = send(client, data, remaining, MSG_NOSIGNAL);
        if (sent == -1 && errno == EINTR)
            continue;
        if (sent <= 0)
            break;
        data += sent;
        remaining -= (size_t)sent;
    }
    json_object_put(snapshot);
    return remaining ? -1 : 0;
}

static int set_client_send_timeout(int client)
{
    struct timeval timeout = {.tv_sec = SEND_TIMEOUT_SECONDS};
    return setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
}

// 기존 클라이언트는 데이터를 보낸 뒤 NUL로 끝나는 JSON 응답을 기다린다.
static int reply_to_request(int client, const HwInfo *hw)
{
    char request[REQUEST_BUFFER_SIZE];
    ssize_t received = recv(client, request, sizeof(request), 0);
    if (received == -1 && errno == EINTR)
        return 0;
    if (received <= 0)
        return -1;
    return send_snapshot(client, hw);
}

static long long monotonic_ms(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) == -1)
        return -1;
    return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

int server_run(const char *interface)
{
    struct sigaction action = {.sa_handler = request_stop};
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) == -1 || sigaction(SIGTERM, &action, NULL) == -1)
        return -1;

    HwInfo hw = {0};
    hw_read_board(&hw.board);
    if (hw_sample(&hw, interface) == -1)
        return -1;

    int listener = open_listener();
    if (listener == -1) {
        int error = errno;
        hw_clear(&hw);
        errno = error;
        return -1;
    }

    int client = -1;
    long long next_sample = 0;
    int result = 0;
    while (!stop_requested) {
        long long now = monotonic_ms();
        if (now == -1) {
            result = -1;
            break;
        }
        if (next_sample == 0)
            next_sample = now + SAMPLE_INTERVAL_MS;
        if (now >= next_sample) {
            if (hw_sample(&hw, interface) == -1)
                perror("Refreshing hardware metrics");
            next_sample = now + SAMPLE_INTERVAL_MS;
        }

        // 연결 중에는 해당 클라이언트의 요청만 처리한다.
        struct pollfd ready = {
            .fd = client == -1 ? listener : client,
            .events = POLLIN
        };
        int status = poll(&ready, 1, (int)(next_sample - now));
        if (status == -1) {
            if (errno == EINTR)
                continue;
            result = -1;
            break;
        }
        if (status == 0 || stop_requested)
            continue;

        if (client == -1) {
            client = accept(listener, NULL, NULL);
            if (client == -1) {
                if (errno == EINTR || errno == ECONNABORTED)
                    continue;
                result = -1;
                break;
            }
            if (set_client_send_timeout(client) == -1) {
                perror("Setting client send timeout");
                close(client);
                client = -1;
            }
        } else if (reply_to_request(client, &hw) == -1) {
            close(client);
            client = -1;
        }
    }
    int error = errno;
    if (client != -1)
        close(client);
    close(listener);
    hw_clear(&hw);
    errno = error;
    return result;
}
