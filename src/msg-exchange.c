#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include "../include/msg-exchange.h"

static int send_all(int socket, const void* buf, size_t len) {
    const unsigned char* ptr = (const unsigned char*)buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t ret = send(socket, ptr + sent, len - sent, 0);
        if (ret < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (ret == 0)
            return -1;
        sent += (size_t)ret;
    }
    return 1;
}

static int recv_all(int socket, void* buf, size_t len) {
    unsigned char* ptr = (unsigned char*)buf;
    size_t recvd = 0;
    while (recvd < len) {
        ssize_t ret = recv(socket, ptr + recvd, len - recvd, 0);
        if (ret < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (ret == 0)
            return -1;
        recvd += (size_t)ret;
    }
    return 1;
}

// manda un msg contenuto in send_buffer inviando prima la dimensione
int send_msg(const char* send_buffer, int socket) {
    if (send_buffer == NULL) {
        return -1;
    }
    size_t len = strlen(send_buffer) + 1;
    if (len > UINT16_MAX) {
        return -1;
    }
    uint16_t lmsg = htons((uint16_t)len);
    if (send_all(socket, &lmsg, sizeof(lmsg)) < 0) {
        return -1;
    }
    if (send_all(socket, send_buffer, len) < 0) {
        return -1;
    }
    return 1;
}

// riceve un msg in recv_buffer verificando la dimensione del buffer
int recv_msg(char* recv_buffer, size_t buf_size, int socket) {
    if (recv_buffer == NULL || buf_size == 0) {
        return -1;
    }
    uint16_t lmsg = 0;
    if (recv_all(socket, &lmsg, sizeof(lmsg)) < 0) {
        return -1;
    }
    size_t len = ntohs(lmsg);
    if (len == 0 || len > buf_size) {
        return -1;
    }
    if (recv_all(socket, recv_buffer, len) < 0) {
        return -1;
    }
    recv_buffer[len - 1] = '\0';
    return 1;
}

// riceve un msg di lunghezza arbitraria (fino a max_len) allocando il buffer
char* recv_msg_alloc(int socket, size_t max_len) {
    uint16_t lmsg = 0;
    if (recv_all(socket, &lmsg, sizeof(lmsg)) < 0) {
        return NULL;
    }
    size_t len = ntohs(lmsg);
    if (len == 0 || len > max_len) {
        return NULL;
    }
    char* buffer = malloc(len);
    if (buffer == NULL) {
        return NULL;
    }
    if (recv_all(socket, buffer, len) < 0) {
        free(buffer);
        return NULL;
    }
    buffer[len - 1] = '\0';
    return buffer;
}

// funzione di utilità per leggere una riga dallo stdin in maniera sicura
int getLine(char* buffer, size_t size) {
    if (buffer == NULL || size == 0) {
        return 0;
    }

    if (fgets(buffer, (int)size, stdin) == NULL) {
        buffer[0] = '\0';
        return 0;
    }

    size_t len = strlen(buffer);
    // rimuovo il carattere \n alla fine della stringa se presente
    if (len > 0 && buffer[len - 1] == '\n') {
        buffer[len - 1] = '\0';
    } else if (len == size - 1) {
        // scarto eventuali caratteri in eccesso sulla stessa riga
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) {
        }
    }

    return 1;
}
