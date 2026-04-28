#pragma once
// Cross-platform socket includes and BSD-socket shim functions for PC/rPi targets.
// Wrap the platform socket API so callers use plain int file descriptors throughout.
// Included by WsServer.h (server: accept) and ws_test_client.h (client: connect/wait).

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

#ifdef _WIN32
static inline int  _wsOpen()                                  { SOCKET s=::socket(AF_INET,SOCK_STREAM,0); return s==INVALID_SOCKET?-1:(int)s; }
static inline void _wsClose(int fd)                           { closesocket((SOCKET)fd); }
static inline int  _wsAcceptFd(int lf)                        { SOCKET s=::accept((SOCKET)lf,nullptr,nullptr); return s==INVALID_SOCKET?-1:(int)s; }
static inline int  _wsConnect(int fd,const sockaddr* a,int l) { return ::connect((SOCKET)fd,a,l); }
static inline int  _wsRecv(int fd,char* b,int n,int f)        { return (int)::recv((SOCKET)fd,b,n,f); }
static inline int  _wsSend(int fd,const void* d,int n,int f)  { return (int)::send((SOCKET)fd,(const char*)d,n,f); }
static inline bool _wsWait(int fd,int sec) {
  fd_set r; FD_ZERO(&r); FD_SET((SOCKET)fd,&r);
  struct timeval tv; tv.tv_sec=sec; tv.tv_usec=0;
  return ::select(0,&r,nullptr,nullptr,&tv)>0;
}
#else
static inline int  _wsOpen()                                  { return ::socket(AF_INET,SOCK_STREAM,0); }
static inline void _wsClose(int fd)                           { ::close(fd); }
static inline int  _wsAcceptFd(int lf)                        { return ::accept(lf,nullptr,nullptr); }
static inline int  _wsConnect(int fd,const sockaddr* a,int l) { return ::connect(fd,a,(socklen_t)l); }
static inline int  _wsRecv(int fd,char* b,int n,int f)        { return (int)::recv(fd,b,n,f); }
static inline int  _wsSend(int fd,const void* d,int n,int f)  { return (int)::send(fd,d,n,f); }
static inline bool _wsWait(int fd,int sec) {
  fd_set r; FD_ZERO(&r); FD_SET(fd,&r);
  struct timeval tv; tv.tv_sec=sec; tv.tv_usec=0;
  return ::select(fd+1,&r,nullptr,nullptr,&tv)>0;
}
#endif
