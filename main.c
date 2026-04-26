#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <unistd.h>

#define PORT 8080
#define MAX_EVENTS 1024
#define BUFFER 1024


int set_nonblocking(int fd){
     int flags = fcntl(fd, F_GETFL, 0);
     return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int create_server(){

    int fd = socket(AF_INET, SOCK_STREAM, 0);

    if(fd < 0){
        perror("server socket");
        return 1;
    }

    int opt = 1;

    /*
        After a TCP connection is closed, the socket may enter TIME_WAIT state where OS keeps the port reserved to ensure delayed or zombie packets 
        dont interfere with current TCP connection. This can prevent rebinding to same port which is painful. So, im just using
        SO_REUSEADDR flag to allow rebinding.

    */
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = INADDR_ANY;

    bind(fd, (struct sockaddr*)&addr, sizeof(addr));
    listen(fd, 128);

    set_nonblocking(fd);    
    return fd;
}


void handle_client(int fd){

    char buf[BUFFER];

    while(1){

        int n = read(fd, buf, BUFFER - 1);

        if(n == -1){

            //EAGAIN and EWOULDBLOCK error numbers mean that file descriptor is empty
            if(errno == EAGAIN ||   errno == EWOULDBLOCK)
                break;
            perror("read");
            close(fd);
            return;        
        }

        // n == 0 means EOF and graceful closing of socket.
        if(n == 0){
            close(fd);
            return ;
        }

        buf[n] = 0;
        
        // stripping away \r\n if not found then just replacing null terminator(\0) with its self.
        buf[strcspn(buf, "\r\n")] = 0;

        if(strcmp(buf, "PING") == 0 || strcmp(buf, "ping") == 0){ 
            write(fd, "PONG\n", 5);
        }
        else{
            write(fd, buf, strlen(buf));
            write(fd, "\n", 1);
        }
    }
}


int main() {
    int server_fd = create_server();

    int epfd = epoll_create1(0);

    struct epoll_event ev;
    struct epoll_event events[MAX_EVENTS];

    ev.events = EPOLLIN;
    ev.data.fd = server_fd;

    // epoll_ctl manages set of file descriptors monitered by an epoll instance. it can add or delete sockets to be monitered.
    epoll_ctl(epfd, EPOLL_CTL_ADD, server_fd, &ev);

    printf("Listening on port %d...\n", PORT);

    while (1) {

        /*
            here n is the number of socket connections/clients where they have actively have data for the server
            or the flag EPOLLIN.

            Instead of iterating through all socket connections, epoll gives only active X amount of users by using registering each client connection and
            getting a specific FD for each client.
        
        */

        int n = epoll_wait(epfd, events, MAX_EVENTS, -1);

        for (int i = 0; i < n; i++) {
            int fd = events[i].data.fd;

            if (fd == server_fd) {
                while (1) {
                    int client_fd = accept(server_fd, NULL, NULL);

                    if (client_fd == -1) {
                        if (errno == EAGAIN || errno == EWOULDBLOCK)
                            break;

                        perror("accept");
                        break;
                    }

                    set_nonblocking(client_fd);

                    ev.events = EPOLLIN | EPOLLET;
                    ev.data.fd = client_fd;

                    epoll_ctl(epfd, EPOLL_CTL_ADD, client_fd, &ev);

                    printf("Client connected: %d\n", client_fd);
                }
            } else {
                handle_client(fd);
            }
        }
    }

    close(server_fd);
    return 0;
}


