#include <arpa/inet.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

int main(void)
{
    struct sockaddr_in addr = {.sin_family = AF_INET};
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t len = sizeof(addr);
    int server = socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0 || bind(server, (struct sockaddr *)&addr, len) < 0 ||
        getsockname(server, (struct sockaddr *)&addr, &len) < 0 || listen(server, 1) < 0) {
        perror("listen on loopback");
        return 1;
    }
    int client = socket(AF_INET, SOCK_STREAM, 0);
    if (client < 0 || connect(client, (struct sockaddr *)&addr, len) < 0) {
        perror("connect to loopback");
        return 1;
    }
    int peer = accept(server, NULL, NULL);
    char byte = 0;
    if (peer < 0 || write(client, "x", 1) != 1 || read(peer, &byte, 1) != 1 || byte != 'x') {
        fputs("loopback exchange failed\n", stderr);
        return 1;
    }
    if (close(peer) < 0 || close(client) < 0 || close(server) < 0) {
        perror("close");
        return 1;
    }
    puts("guest TCP loopback bind/connect/exchange/close passed");
    return 0;
}
