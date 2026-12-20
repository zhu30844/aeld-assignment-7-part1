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
#include <time.h>
// freebsd version required
#include "./queue.h"
#include <pthread.h>
#define PORT "9000"
#define BUFFER_SIZE 1024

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
    char *packet = NULL;
    size_t packet_len = 0;
    ssize_t nread;

    while (((nread = recv(cfd, buf, BUFFER_SIZE, 0))) > 0)
    {

        char *tmp = realloc(packet, packet_len + nread);
        if (tmp == NULL)
        {
            free(packet);
            return;
        }
        packet = tmp;
        memcpy(packet + packet_len, buf, nread);
        packet_len += nread;
        if (buf[nread - 1] == '\n')
            break;
    }

    if (packet_len == 0 || packet[packet_len - 1] != '\n')
    {
        free(packet);
        return;
    }

    pthread_mutex_lock(&file_mutex);
    FILE *fp = fopen("/var/tmp/aesdsocketdata", "a+");
    if (fp != NULL)
    {
        fwrite(packet, 1, packet_len, fp);
        fseek(fp, 0, SEEK_SET);
        while (fgets(buf, BUFFER_SIZE, fp) != NULL)
            if (send(cfd, buf, strlen(buf), 0) == -1)
                break;
        fclose(fp);
    }
    else
    {
        syslog(LOG_ERR, "Could not open file");
    }
    pthread_mutex_unlock(&file_mutex);
    free(packet);
}

static void timestamp_callback(union sigval sv)
{
    char line[128];
    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    size_t len = strftime(line, sizeof(line), "timestamp:%a, %d %b %Y %T %z\n", &tm_now);
    pthread_mutex_lock(&file_mutex);
    FILE *fp = fopen("/var/tmp/aesdsocketdata", "a");
    if (fp != NULL)
    {
        fwrite(line, 1, len, fp);
        fclose(fp);
    }
    pthread_mutex_unlock(&file_mutex);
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
    timer_t timerid;
    struct sigevent sev;
    memset(&sev, 0, sizeof(sev));
    sev.sigev_notify = SIGEV_THREAD;
    sev.sigev_notify_function = timestamp_callback;
    if (timer_create(CLOCK_MONOTONIC, &sev, &timerid) == -1)
    {
        syslog(LOG_ERR, "timer_create failed: %s", strerror(errno));
        exit(-1);
    }

    struct itimerspec its;
    its.it_value.tv_sec = 10;
    its.it_value.tv_nsec = 0;
    its.it_interval.tv_sec = 10;
    its.it_interval.tv_nsec = 0;

    if (timer_settime(timerid, 0, &its, NULL) == -1)
    {
        syslog(LOG_ERR, "timer_settime failed: %s", strerror(errno));
        exit(-1);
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
            if (errno != EINTR)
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
        struct thread_node *n, *tmp;
        SLIST_FOREACH_SAFE(n, &head, entries, tmp)
        {
            if (n->complete)
            {
                pthread_join(n->tid, NULL);
                SLIST_REMOVE(&head, n, thread_node, entries);
                free(n);
            }
        }
    }

    if (caught_signal)
    {
        syslog(LOG_DEBUG, "Caught signal, exiting");
    }

    // cleanup
    close(sfd);
    timer_delete(timerid);
    struct thread_node *n;
    SLIST_FOREACH(n, &head, entries)
    shutdown(n->cfd, SHUT_RDWR);

    while (!SLIST_EMPTY(&head))
    {
        n = SLIST_FIRST(&head);
        pthread_join(n->tid, NULL);
        SLIST_REMOVE_HEAD(&head, entries);
        free(n);
    }

    pthread_mutex_lock(&file_mutex);
    unlink("/var/tmp/aesdsocketdata");
    pthread_mutex_unlock(&file_mutex);

    
    pthread_mutex_destroy(&file_mutex);
    closelog();
    return 0;
}