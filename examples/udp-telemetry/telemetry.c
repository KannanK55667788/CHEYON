/* Independent educational example; not CHEYON production protocol. */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define PORT 55123
#define SAMPLE "seq=1 rpm=1200 gear=D speed_kmh=17"

int main(int argc, char **argv) {
    struct sockaddr_in addr;
    int fd, rx;
    if (argc == 2 && strcmp(argv[1], "recv") == 0) rx = 1;
    else if (argc == 3 && strcmp(argv[1], "send") == 0) rx = 0;
    else { fprintf(stderr, "Usage: %s recv | send IPv4\n", argv[0]); return 2; }
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    if (rx) addr.sin_addr.s_addr = htonl(INADDR_ANY);
    else if (inet_pton(AF_INET, argv[2], &addr.sin_addr) != 1) {
        fprintf(stderr, "Invalid IPv4 address\n"); return 2;
    }
    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { perror("socket"); return 1; }
    if (rx) {
        char buf[256];
        ssize_t n;
        if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
            perror("bind"); close(fd); return 1;
        }
        printf("Listening on UDP %d\n", PORT); fflush(stdout);
        do { n = recvfrom(fd, buf, sizeof(buf)-1, 0, NULL, NULL); }
        while (n < 0 && errno == EINTR);
        if (n < 0) { perror("recvfrom"); close(fd); return 1; }
        buf[n] = '\0';
        printf("Received: %s\n", buf);
    } else {
        ssize_t n = sendto(fd, SAMPLE, sizeof(SAMPLE)-1, 0,
                           (struct sockaddr *)&addr, sizeof(addr));
        if (n != (ssize_t)(sizeof(SAMPLE)-1)) {
            if (n < 0) perror("sendto"); else fprintf(stderr, "Unexpected send length\n");
            close(fd); return 1;
        }
        printf("Sent: %s\n", SAMPLE);
    }
    close(fd);
    return 0;
}
