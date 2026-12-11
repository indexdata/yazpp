/* This file is part of the yazpp toolkit.
 * Copyright (C) Index Data
 * See the file LICENSE for details.
 */

/*
 * Tests that a PDU_Assoc closed with output still queued can connect
 * again: the close must not carry over to the new connection. Client
 * and an echo server share one SocketManager on a Unix socket.
 */
#if HAVE_CONFIG_H
#include <config.h>
#endif
#include <yaz/test.h>
#include <stdlib.h>

#ifndef _WIN32
#include <yazpp/pdu-assoc.h>
#include <yazpp/socket-manager.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

using namespace yazpp_1;

namespace {

class Session : public IPDU_Observer {
    IPDU_Observable *m_obs;
public:
    Session(IPDU_Observable *obs) : m_obs(obs) {}
    void recv_PDU(const char *buf, int len) { m_obs->send_PDU(buf, len); }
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

class Client : public IPDU_Observer {
public:
    int received;
    int fails;
    Client() : received(0), fails(0) {}
    void recv_PDU(const char *, int) { received++; }
    void connectNotify() {}
    void failNotify() { fails++; }
    void timeoutNotify() {}
    IPDU_Observer *sessionNotify(IPDU_Observable *, int) { return 0; }
};

// Makes processEvent return at least once a second.
class Ticker : public ISocketObserver {
public:
    int fds[2];
    Ticker() { if (pipe(fds)) abort(); }
    ~Ticker() { ::close(fds[0]); ::close(fds[1]); }
    void socketNotify(int) {}
};

double now()
{
    struct timeval tv;
    gettimeofday(&tv, 0);
    return tv.tv_sec + tv.tv_usec / 1e6;
}

// A complete BER PDU: SEQUENCE with a body of 10 bytes.
const char pdu[] = "\x30\x0a" "0123456789";
const int pdu_len = 12;

// Runs events until the client has received n PDUs or has failed,
// for at most 5 seconds.
void wait_for(SocketManager *mgr, Client *client, int n)
{
    double end = now() + 5;
    while (client->received < n && !client->fails && now() < end)
        mgr->processEvent();
}

void test_reconnect_after_close()
{
    SocketManager mgr;
    Ticker ticker;
    mgr.addObserver(ticker.fds[0], &ticker);
    mgr.maskObserver(&ticker, SOCKET_OBSERVE_READ);
    mgr.timeoutObserver(&ticker, 1);

    char dir[] = "/tmp/yazpp-reconnect.XXXXXX";
    if (!mkdtemp(dir))
        abort();
    char addr[300];
    snprintf(addr, sizeof(addr), "unix:%s/socket", dir);

    Listener listener;
    PDU_Assoc *server = new PDU_Assoc(&mgr);
    YAZ_CHECK_EQ(server->listen(&listener, addr), 0);

    Client client;
    PDU_Assoc *assoc = new PDU_Assoc(&mgr);
    YAZ_CHECK_EQ(assoc->connect(&client, addr), 0);
    // still connecting, so this is queued and the close is deferred
    assoc->send_PDU(pdu, pdu_len);
    assoc->close_session();

    // connect again; the old connection goes without notification
    YAZ_CHECK_EQ(assoc->connect(&client, addr), 0);
    assoc->send_PDU(pdu, pdu_len);
    wait_for(&mgr, &client, 1);
    YAZ_CHECK_EQ(client.received, 1);

    // the queue emptied after the first send; the session must live on
    assoc->send_PDU(pdu, pdu_len);
    wait_for(&mgr, &client, 2);
    YAZ_CHECK_EQ(client.received, 2);
    YAZ_CHECK_EQ(client.fails, 0);

    assoc->destroy();
    delete assoc;
    // let the server session see the close
    double end = now() + 2;
    while (now() < end)
        mgr.processEvent();
    mgr.deleteObserver(&ticker);
    server->destroy();
    delete server;
    char path[320];
    snprintf(path, sizeof(path), "%s/socket", dir);
    unlink(path);
    rmdir(dir);
}

}

int main(int argc, char **argv)
{
    YAZ_CHECK_INIT(argc, argv);
    signal(SIGPIPE, SIG_IGN);
    alarm(60);
    test_reconnect_after_close();
    YAZ_CHECK_TERM;
}
#else
int main(int argc, char **argv)
{
    return 77;   // POSIX sockets; skipped on Windows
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
