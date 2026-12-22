#ifndef MSG_EXC_H
#define MSG_EXC_H

#include <stddef.h>
#include "constants.h"

int send_msg(const char* send_buffer, int socket);
int recv_msg(char* recv_buffer, size_t buf_size, int socket);
char* recv_msg_alloc(int socket, size_t max_len);
int getLine(char* buff, size_t size);

#endif
