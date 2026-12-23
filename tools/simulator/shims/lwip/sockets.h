#pragma once
// No network: a socket never opens.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
inline int lwip_socket(int, int, int) { return -1; }
#define socket(domain, type, protocol) lwip_socket(domain, type, protocol)
