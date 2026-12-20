#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <syslog.h>
#include <stdbool.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <errno.h>
#include <unistd.h>
#include <netdb.h>
#include <string.h>
#include <signal.h>
// freebsd version required
#include "./queue.h"
#include <pthread.h>
#define PORT "9000"
#define BUFFER_SIZE 1024
#define PACKAGE_BUFFER_SIZE 1024

struct thread_node
{
    pthread_t tid;
    int cfd;
    bool complete;
    struct sockaddr_storage peer_addr;
    socklen_t peer_addrlen;
    SLIST_ENTRY(thread_node)
    entries;
};

static volatile sig_atomic_t caught_signal = 0;
static pthread_mutex_t file_mutex = PTHREAD_MUTEX_INITIALIZER;

SLIST_HEAD(listhead, thread_node)
head;

static void signal_handler(int signum)
{
    int errno_saved = errno;
    if (signum == SIGINT || signum == SIGTERM)
    {
        caught_signal = 1;
    }
    errno = errno_saved;
}

static void client_handler(int cfd)
{
    char buf[BUFFER_SIZE];
    ssize_t nread;
    size_t package_len[PACKAGE_BUFFER_SIZE];
    FILE *fp = fopen("/var/tmp/aesdsocketdata", "a+");
    if (fp == NULL)
    {
        syslog(LOG_ERR, "Could not open file");
        return;
    }

    char *package_index[PACKAGE_BUFFER_SIZE];
    int package_lines = 0;
    for (; (((nread = recv(cfd, buf, BUFFER_SIZE, 0))) > 0) && (package_lines < PACKAGE_BUFFER_SIZE - 1); package_lines++)
    {
        package_index[package_lines] = malloc(nread + 1);
        package_len[package_lines] = nread;
        memcpy(package_index[package_lines], buf, nread);
        if (buf[nread - 1] == '\n')
        {
            package_lines++;
            break;
        }
    }
    pthread_mutex_lock(&file_mutex);
    for (int i = 0; i < package_lines; i++)
    {
        fwrite(package_index[i], sizeof(char), package_len[i], fp);
    }
    fseek(fp, 0, SEEK_SET);
    while (fgets(buf, BUFFER_SIZE, fp) != NULL)
        send(cfd, buf, strlen(buf), 0);
    pthread_mutex_unlock(&file_mutex);

    for (int i = 0; i < package_lines; i++)
        free(package_index[i]);
    fclose(fp);
}

static void *client_thread(void *arg)
{
    char host[NI_MAXHOST], service[NI_MAXSERV];
    struct thread_node *node = arg;
    int s = getnameinfo((struct sockaddr *)&node->peer_addr,
                        node->peer_addrlen, host, NI_MAXHOST,
                        service, NI_MAXSERV, NI_NUMERICHOST | NI_NUMERICSERV);
    if (s == 0)
        syslog(LOG_DEBUG, "Accepted connection from %s:%s", host, service);

    client_handler(node->cfd);
    close(node->cfd);
    node->complete = true;

    if (s == 0)
        syslog(LOG_DEBUG, "Closed connection from %s", host);
    return NULL;
}

int main(int argc, char *argv[])
{
    struct sigaction new_action;
    SLIST_INIT(&head);
    memset(&new_action, 0, sizeof(new_action));
    new_action.sa_handler = signal_handler;
    sigemptyset(&new_action.sa_mask);
    new_action.sa_flags = 0;

    if (sigaction(SIGINT, &new_action, NULL) != 0)
    {
        fprintf(stderr, "Error %d (%s) registering for SIGTERM", errno, strerror(errno));
        exit(-1);
    }
    if (sigaction(SIGTERM, &new_action, NULL) != 0)
    {
        fprintf(stderr, "Error %d (%s) registering for SIGTERM", errno, strerror(errno));
        exit(-1);
    }

    openlog(NULL, 0, LOG_USER);

    bool daemonize = false;
    if (argc > 1 && strcmp(argv[1], "-d") == 0)
    {
        daemonize = true;
    }

    // mainly from man getaddrinfo example
    int sfd, s;
    socklen_t peer_addrlen;
    struct addrinfo hints;
    struct addrinfo *result, *rp;
    struct sockaddr_storage peer_addr;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;
    hints.ai_protocol = 0;
    hints.ai_canonname = NULL;
    hints.ai_addr = NULL;
    hints.ai_next = NULL;

    s = getaddrinfo(NULL, PORT, &hints, &result);
    if (s != 0)
    {
        syslog(LOG_ERR, "getaddrinfo failed: %s", gai_strerror(s));
        exit(-1);
    }

    for (rp = result; rp != NULL; rp = rp->ai_next)
    {
        sfd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sfd == -1)
            continue;
        int optval = 1;
        setsockopt(sfd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));
        if (bind(sfd, rp->ai_addr, rp->ai_addrlen) == 0)
            break;
        close(sfd);
    }

    freeaddrinfo(result);

    if (rp == NULL)
    {
        syslog(LOG_ERR, "Could not bind");
        exit(-1);
    }

    if (daemonize)
    {
        if (daemon(0, 0) == -1)
        {
            syslog(LOG_ERR, "Could not daemonize");
            exit(-1);
        }
    }

    if (listen(sfd, 5) == -1)
    {
        syslog(LOG_ERR, "Could not listen");
        exit(-1);
    }

    // inf loop for accepting and handling connections
    while (!caught_signal)
    {

        peer_addrlen = sizeof(peer_addr);

        int cfd = accept(sfd, (struct sockaddr *)&peer_addr, &peer_addrlen);
        if (cfd == -1)
        {
            syslog(LOG_ERR, "accept failed: %s", strerror(errno));
            continue;
        }
        struct thread_node *node = malloc(sizeof(*node));
        if (node == NULL)
        {
            syslog(LOG_ERR, "malloc failed");
            close(cfd);
            continue;
        }
        node->cfd = cfd;
        node->complete = false;
        node->peer_addr = peer_addr;
        node->peer_addrlen = peer_addrlen;
        int rc = pthread_create(&node->tid, NULL, client_thread, node);
        if (rc != 0)
        {
            syslog(LOG_ERR, "pthread failed: %s", strerror(rc));
            close(cfd);
            free(node);
            continue;
        }
        SLIST_INSERT_HEAD(&head, node, entries);
        // handle client data here
    }

    if (caught_signal)
    {
        syslog(LOG_DEBUG, "Caught signal, exiting");
    }

    // cleanup
    close(sfd);
    unlink("/var/tmp/aesdsocketdata");
    closelog();

    return 0;
}