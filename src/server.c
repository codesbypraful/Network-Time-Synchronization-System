#define _POSIX_C_SOURCE 200809L
#include "protocol.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct {
    int sock;
    struct sockaddr_in peer;
    socklen_t peer_len;
    char request[MAX_PACKET];
    double processing_delay_ms;
} job_t;

static void *handle_request(void *arg) {
    job_t *job = (job_t *)arg;
    unsigned long long seq = 0;
    double t1 = 0.0;
    char type[32] = {0};
    if (sscanf(job->request, "%31[^,],%llu,%lf", type, &seq, &t1) != 3 || strcmp(type, "SYNC_REQ") != 0) {
        free(job);
        return NULL;
    }
    double t2 = wall_time_sec();
    sleep_ms(job->processing_delay_ms);
    double t3 = wall_time_sec();
    char response[MAX_PACKET];
    int n = snprintf(response, sizeof(response), "SYNC_REPLY,%llu,%.9f,%.9f,%.9f\n", seq, t1, t2, t3);
    if (n > 0 && (size_t)n < sizeof(response)) {
        if (sendto(job->sock, response, (size_t)n, 0, (struct sockaddr *)&job->peer, job->peer_len) < 0)
            perror("sendto");
    }
    printf("Replied to %s:%u seq=%llu\n", inet_ntoa(job->peer.sin_addr), ntohs(job->peer.sin_port), seq);
    free(job);
    return NULL;
}

int main(int argc, char **argv) {
    const char *bind_ip = "0.0.0.0";
    int port = DEFAULT_PORT;
    double delay_ms = 0.0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--host") && i + 1 < argc) bind_ip = argv[++i];
        else if (!strcmp(argv[i], "--port") && i + 1 < argc) port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--processing-delay-ms") && i + 1 < argc) delay_ms = atof(argv[++i]);
        else { fprintf(stderr, "Usage: %s [--host IP] [--port PORT] [--processing-delay-ms N]\n", argv[0]); return 2; }
    }
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) { perror("socket"); return 1; }
    int reuse = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET; addr.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, bind_ip, &addr.sin_addr) != 1) { fprintf(stderr, "Invalid bind IP\n"); close(sock); return 2; }
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) { perror("bind"); close(sock); return 1; }
    printf("C UDP time server listening on %s:%d; processing delay %.2f ms\n", bind_ip, port, delay_ms);
    printf("Supports multiple clients using one worker thread per request. Ctrl+C to stop.\n");
    for (;;) {
        job_t *job = calloc(1, sizeof(*job));
        if (!job) { perror("calloc"); continue; }
        job->peer_len = sizeof(job->peer);
        ssize_t got = recvfrom(sock, job->request, sizeof(job->request)-1, 0,
                               (struct sockaddr *)&job->peer, &job->peer_len);
        if (got < 0) { perror("recvfrom"); free(job); continue; }
        job->request[got] = '\0'; job->sock = sock; job->processing_delay_ms = delay_ms;
        pthread_t thread;
        if (pthread_create(&thread, NULL, handle_request, job) != 0) {
            perror("pthread_create"); free(job); continue;
        }
        pthread_detach(thread);
    }
    close(sock);
    return 0;
}
