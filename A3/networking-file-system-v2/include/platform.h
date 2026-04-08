#ifndef V2_PLATFORM_H
#define V2_PLATFORM_H

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <direct.h>
#define CLOSESOCKET closesocket
#define MKDIR(path, mode) _mkdir(path)
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#define CLOSESOCKET close
#define MKDIR(path, mode) mkdir(path, mode)
#endif

#endif
