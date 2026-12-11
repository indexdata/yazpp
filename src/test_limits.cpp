/* This file is part of the yazpp toolkit.
 * Copyright (C) Index Data
 * See the file LICENSE for details.
 */

/*
 * Tests PDU_Assoc request deadlines, receive limits and session limits
 * with a client thread talking to a server on a Unix socket. The server
 * echoes every PDU it receives, or, with reply_and_close, answers with
 * more than a socket buffer holds and closes the session.
 */
#if HAVE_CONFIG_H
#include <config.h>
#endif
#include <yaz/test.h>
#include <stdlib.h>

#ifndef _WIN32
#include <yazpp/pdu-assoc.h>
#include <yazpp/socket-manager.h>
#include <yaz/log.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

using namespace yazpp_1;

namespace {

pthread_mutex_t sessions_mutex = PTHREAD_MUTEX_INITIALIZER;
int sessions_alive = 0;

void sessions_add(int d)
{
    pthread_mutex_lock(&sessions_mutex);
    sessions_alive += d;
    pthread_mutex_unlock(&sessions_mutex);
}

int sessions_get()
{
    pthread_mutex_lock(&sessions_mutex);
    int n = sessions_alive;
    pthread_mutex_unlock(&sessions_mutex);
    return n;
}

size_t make_pdu(char *buf, size_t len);

bool reply_and_close = false;
const int reply_pdus = 40;
const size_t reply_body = 60000;

class Session : public IPDU_Observer {
    IPDU_Observable *m_obs;
public:
    Session(IPDU_Observable *obs) : m_obs(obs) { sessions_add(1); }
    ~Session() { sessions_add(-1); }
    void recv_PDU(const char *buf, int len)
    {
        if (!reply_and_close)
        {
            m_obs->send_PDU(buf, len);
            return;
        }
        static char reply[70000];
        size_t reply_len = make_pdu(reply, reply_body);
        for (int i = 0; i < reply_pdus; i++)
            m_obs->send_PDU(reply, reply_len);
        // the output is queued, so the close waits for it
        m_obs->close_session();
    }
    void connectNotify() {}
    void failNotify() { close(); }
    void timeoutNotify() { close(); }
    IPDU_Observer *sessionNotify(IPDU_Observable *, int) { return 0; }
    void close()
    {
        m_obs->destroy();
        delete m_obs;
        delete this;
    }
};

class Listener : public IPDU_Observer {
public:
    void recv_PDU(const char *, int) {}
    void connectNotify() {}
    void failNotify() {}
    void timeoutNotify() {}
    IPDU_Observer *sessionNotify(IPDU_Observable *obs, int)
    {
        return new Session(obs);
    }
};

// Wakes the server loop when the client thread is done.
class Waker : public ISocketObserver {
public:
    int fds[2];
    volatile bool done;
    Waker() : done(false) { if (pipe(fds)) abort(); }
    ~Waker() { ::close(fds[0]); ::close(fds[1]); }
    void socketNotify(int event)
    {
        char c;
        if ((event & SOCKET_OBSERVE_READ) && read(fds[0], &c, 1) == 1)
            done = true;
    }
    void wake()
    {
        if (write(fds[1], "x", 1) != 1)
            abort();
    }
};

double now()
{
    struct timeval tv;
    gettimeofday(&tv, 0);
    return tv.tv_sec + tv.tv_usec / 1e6;
}

char sock_path[256];
SocketManager *test_mgr;

int client_connect()
{
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, sock_path);
    if (fd < 0 || connect(fd, (struct sockaddr *) &addr, sizeof(addr)))
    {
        perror("connect");
        abort();
    }
    return fd;
}

bool client_send(int fd, const char *buf, size_t len)
{
    return send(fd, buf, len, MSG_NOSIGNAL) == (ssize_t) len;
}

// Waits up to timeout seconds. Returns 1 if len bytes were received,
// 0 if the server closed the connection, -1 on timeout.
int client_recv(int fd, size_t len, double timeout)
{
    double end = now() + timeout;
    size_t got = 0;
    while (got < len)
    {
        struct pollfd p = {fd, POLLIN, 0};
        int ms = (int) ((end - now()) * 1000);
        if (ms <= 0 || poll(&p, 1, ms) <= 0)
            return -1;
        char buf[8192];
        ssize_t r = recv(fd, buf, sizeof(buf), 0);
        if (r <= 0)
            return 0;
        got += r;
    }
    return 1;
}

// A complete BER PDU: SEQUENCE with a body of len bytes.
size_t make_pdu(char *buf, size_t len)
{
    buf[0] = 0x30;
    buf[1] = (char) 0x82;
    buf[2] = (char) (len >> 8);
    buf[3] = (char) len;
    memset(buf + 4, 'x', len);
    return len + 4;
}

bool send_request(int fd)
{
    char buf[20];
    size_t len = make_pdu(buf, 10);
    return client_send(fd, buf, len);
}

bool echo(int fd, size_t body)
{
    static char buf[70000];
    size_t len = make_pdu(buf, body);
    return client_send(fd, buf, len) && client_recv(fd, len, 3) == 1;
}

struct Result {
    double elapsed;
    int ok[6];
};

typedef void (*Scenario)(Result *r);

struct ClientArgs {
    Scenario scenario;
    Result *result;
    Waker *waker;
};

void *client_thread(void *p)
{
    ClientArgs *a = (ClientArgs *) p;
    a->scenario(a->result);
    a->waker->wake();
    return 0;
}

// Runs a client scenario against a server configured by the callers.
void run(PDU_Assoc *assoc, Scenario scenario, Result *result, bool threaded)
{
    char dir[] = "/tmp/yazpp-limits.XXXXXX";
    if (!mkdtemp(dir))
        abort();
    snprintf(sock_path, sizeof(sock_path), "%s/socket", dir);
    char addr[300];
    snprintf(addr, sizeof(addr), "unix:%s", sock_path);

    Listener listener;
    memset(result, 0, sizeof(*result));
    result->elapsed = -1;
    if (assoc->listen(&listener, addr))
    {
        fprintf(stderr, "listen %s failed\n", addr);
        abort();
    }
    Waker waker;
    test_mgr->addObserver(waker.fds[0], &waker);
    test_mgr->maskObserver(&waker, SOCKET_OBSERVE_READ);
    // wake up every second, so the loops below see the time
    test_mgr->timeoutObserver(&waker, 1);

    ClientArgs args = {scenario, result, &waker};
    pthread_t tid;
    pthread_create(&tid, 0, client_thread, &args);
    while (!waker.done)
        test_mgr->processEvent();
    pthread_join(tid, 0);
    // The client closed its connections; let sessions see that.
    double end = now() + 5;
    while (sessions_get() > 0 && now() < end)
    {
        if (threaded)
            usleep(10000);
        else
            test_mgr->processEvent();
    }
    YAZ_CHECK_EQ(sessions_get(), 0);
    test_mgr->deleteObserver(&waker);
    assoc->destroy();
    delete assoc;
    unlink(sock_path);
    rmdir(dir);
}

// Waits until a tenth of a second before the next whole second. The
// server keeps time in whole seconds, so a deadline started then is
// the one most likely to expire early.
void near_second_end()
{
    double t = now();
    double wait = 0.9 - (t - (long) t);
    if (wait < 0)
        wait += 1.0;
    usleep((useconds_t) (wait * 1e6));
}

// Sends one byte of an incomplete PDU every half second.
void trickle(Result *r)
{
    near_second_end();
    int fd = client_connect();
    double start = now();
    char hdr[] = {0x30, 0x40};
    client_send(fd, hdr, 2);
    for (int i = 0; i < 12; i++)
    {
        usleep(500000);
        if (!client_send(fd, "x", 1) || client_recv(fd, 1, 0.01) == 0)
        {
            r->elapsed = now() - start;
            break;
        }
    }
    close(fd);
}

void silent(Result *r)
{
    near_second_end();
    int fd = client_connect();
    double start = now();
    if (client_recv(fd, 1, 6) == 0)
        r->elapsed = now() - start;
    close(fd);
}

// Complete PDUs clear the deadline, so pauses between them are allowed.
void keepalive(Result *r)
{
    int fd = client_connect();
    r->ok[0] = echo(fd, 10);
    sleep(3);
    r->ok[1] = echo(fd, 10);
    sleep(3);
    r->ok[2] = echo(fd, 10);
    close(fd);
}

void silent_then_echo(Result *r)
{
    int fd = client_connect();
    sleep(3);
    r->ok[0] = echo(fd, 10);
    close(fd);
}

void large_pdu(Result *r)
{
    int fd = client_connect();
    r->ok[0] = echo(fd, 600);
    static char buf[70000];
    size_t len = make_pdu(buf, 4000);
    client_send(fd, buf, len);
    r->ok[1] = client_recv(fd, len, 3) == 0;
    close(fd);
}

void sessions(Result *r)
{
    int a = client_connect();
    int b = client_connect();
    r->ok[0] = echo(a, 10) && echo(b, 10);
    int c = client_connect();
    r->ok[1] = client_recv(c, 1, 3) == 0;   // closed by the server
    close(c);
    close(a);
    usleep(500000);
    int d = client_connect();
    r->ok[2] = echo(d, 10);                // the slot of a is reused
    r->ok[3] = echo(b, 10);
    close(b);
    close(d);
}

// Reads the replies only after the server has closed the session, so
// the server must queue them and close when they are sent.
void slow_reader(Result *r)
{
    int fd = client_connect();
    r->ok[0] = send_request(fd);
    usleep(300000);
    r->ok[1] = client_recv(fd, reply_pdus * (reply_body + 4), 5) == 1;
    r->ok[2] = client_recv(fd, 1, 3) == 0;
    close(fd);
}

void test_deadlines()
{
    Result r;
    PDU_Assoc *assoc = new PDU_Assoc(test_mgr);
    assoc->set_request_timeout(2);
    run(assoc, trickle, &r, false);
    // The deadline must not expire before its 2 seconds.
    YAZ_CHECK(r.elapsed >= 1.9 && r.elapsed <= 4.5);
    if (!(r.elapsed >= 1.9 && r.elapsed <= 4.5))
        fprintf(stderr, "trickle: closed after %.2f seconds\n", r.elapsed);

    assoc = new PDU_Assoc(test_mgr);
    assoc->set_request_timeout(2);
    run(assoc, silent, &r, false);
    YAZ_CHECK(r.elapsed >= 1.9 && r.elapsed <= 4.5);
    if (!(r.elapsed >= 1.9 && r.elapsed <= 4.5))
        fprintf(stderr, "silent: closed after %.2f seconds\n", r.elapsed);

    assoc = new PDU_Assoc(test_mgr);
    assoc->set_request_timeout(2);
    run(assoc, keepalive, &r, false);
    YAZ_CHECK(r.ok[0] && r.ok[1] && r.ok[2]);

    assoc = new PDU_Assoc(test_mgr);
    assoc->set_request_timeout(0);
    run(assoc, silent_then_echo, &r, false);
    YAZ_CHECK(r.ok[0]);
}

void test_max_recv_bytes()
{
    Result r;
    PDU_Assoc *assoc = new PDU_Assoc(test_mgr);
    assoc->set_max_recv_bytes(1024);
    run(assoc, large_pdu, &r, false);
    YAZ_CHECK(r.ok[0]);
    YAZ_CHECK(r.ok[1]);
}

// The session must be told when its deferred close is done, or it is
// never deleted, which run checks.
void test_close_after_queued_output()
{
    Result r;
    reply_and_close = true;
    PDU_Assoc *assoc = new PDU_Assoc(test_mgr);
    run(assoc, slow_reader, &r, false);
    reply_and_close = false;
    YAZ_CHECK(r.ok[0]);
    YAZ_CHECK(r.ok[1]);
    YAZ_CHECK(r.ok[2]);
}

void test_max_sessions(bool threaded)
{
    Result r;
    PDU_Assoc *assoc = threaded ? new PDU_AssocThread(test_mgr)
        : new PDU_Assoc(test_mgr);
    assoc->set_max_sessions(2);
    run(assoc, sessions, &r, threaded);
    YAZ_CHECK(r.ok[0]);
    YAZ_CHECK(r.ok[1]);
    YAZ_CHECK(r.ok[2]);
    YAZ_CHECK(r.ok[3]);
}

}

int main(int argc, char **argv)
{
    YAZ_CHECK_INIT(argc, argv);
    signal(SIGPIPE, SIG_IGN);
    alarm(120);
    SocketManager mgr;
    test_mgr = &mgr;
    test_deadlines();
    test_max_recv_bytes();
    test_close_after_queued_output();
    test_max_sessions(false);
#if YAZ_POSIX_THREADS
    test_max_sessions(true);
#endif
    YAZ_CHECK_TERM;
}
#else
int main(int argc, char **argv)
{
    return 77;   // POSIX sockets and threads; skipped on Windows
}
#endif
/*
 * Local variables:
 * c-basic-offset: 4
 * c-file-style: "Stroustrup"
 * indent-tabs-mode: nil
 * End:
 * vim: shiftwidth=4 tabstop=8 expandtab
 */
