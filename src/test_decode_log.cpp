/* This file is part of the yazpp toolkit.
 * Copyright (C) Index Data
 * See the file LICENSE for details.
 */

/*
 * A PDU that fails to decode is logged for diagnosis. The amount logged
 * must stay small however large the PDU from the peer is.
 */
#if HAVE_CONFIG_H
#include <config.h>
#endif
#include <yazpp/z-assoc.h>
#include <yaz/log.h>
#include <yaz/test.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using namespace yazpp_1;

namespace {

const char *log_name = "test_decode_log.out";

class Transport : public IPDU_Observable {
public:
    int shutdowns;
    Transport() : shutdowns(0) {}
    int send_PDU(const char *, int) { return 0; }
    int connect(IPDU_Observer *, const char *) { return 0; }
    int listen(IPDU_Observer *, const char *) { return 0; }
    void shutdown() { shutdowns++; }
    IPDU_Observable *clone() { return new Transport; }
    void destroy() {}
    void idleTime(int) {}
    const char *getpeername() { return "test"; }
    void close_session() {}
};

class Assoc : public Z_Assoc {
public:
    int fails, gdus;
    Assoc(Transport *t) : Z_Assoc(t), fails(0), gdus(0) {}
    void recv_GDU(Z_GDU *, int) { gdus++; }
    void connectNotify() {}
    void failNotify() { fails++; }
    void timeoutNotify() {}
    IPDU_Observer *sessionNotify(IPDU_Observable *, int) { return 0; }
};

long log_size()
{
    FILE *f = fopen(log_name, "rb");
    if (!f)
        return -1;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fclose(f);
    return size;
}

// A SEQUENCE holding n empty OCTET STRINGs: valid BER, but not a GDU.
char *make_pdu(int n, int *len)
{
    int body = 2 * n;
    char *buf = (char *) malloc(body + 5);
    buf[0] = 0x30;
    buf[1] = (char) 0x83;
    buf[2] = (char) (body >> 16);
    buf[3] = (char) (body >> 8);
    buf[4] = (char) body;
    for (int i = 0; i < n; i++)
    {
        buf[5 + 2 * i] = 0x04;
        buf[6 + 2 * i] = 0x00;
    }
    *len = body + 5;
    return buf;
}

void test_decode_failure_log()
{
    int len;
    char *buf = make_pdu(1 << 19, &len);    // 1 MiB
    remove(log_name);
    yaz_log_init_file(log_name);
    {
        Transport *t = new Transport;
        Assoc assoc(t);
        assoc.recv_PDU(buf, len);
        YAZ_CHECK_EQ(assoc.fails, 1);
        YAZ_CHECK_EQ(assoc.gdus, 0);
        YAZ_CHECK_EQ(t->shutdowns, 1);
    }
    yaz_log_init_file(0);
    long size = log_size();
    // Before the limit, the whole PDU was dumped: tens of MiB.
    YAZ_CHECK(size > 0 && size < 64 * 1024);
    remove(log_name);
    free(buf);
}

}

int main(int argc, char **argv)
{
    YAZ_CHECK_INIT(argc, argv);
    test_decode_failure_log();
    YAZ_CHECK_TERM;
}
/*
 * Local variables:
 * c-basic-offset: 4
 * c-file-style: "Stroustrup"
 * indent-tabs-mode: nil
 * End:
 * vim: shiftwidth=4 tabstop=8 expandtab
 */
