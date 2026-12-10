/* This file is part of the yazpp toolkit.
 * Copyright (C) Index Data
 * See the file LICENSE for details.
 */

/*
 * ZOOM-C returns NULL for values that are not there: a result-set
 * option that was never set, and the render and raw forms of a
 * surrogate diagnostic record. The ZOOM C++ wrappers must return an
 * empty string for those, not construct a std::string from NULL.
 *
 * A child process runs a server on a Unix socket. Its searches report
 * one hit, and the record for it is a surrogate diagnostic, which the
 * server sends.
 */
#if HAVE_CONFIG_H
#include <config.h>
#endif
#include <yaz/test.h>

#ifdef _WIN32
int main(int argc, char **argv)
{
    return 77;
}
#else
#include "zoom.h"
#include <yazpp/z-server.h>
#include <yazpp/pdu-assoc.h>
#include <yazpp/socket-manager.h>
#include <yaz/diagbib1.h>
#include <yaz/oid_db.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>

class Records : public yazpp_1::Yaz_Facility_Retrieval {
public:
    int sr_init(Z_InitRequest *, Z_InitResponse *) { return 1; }
    void sr_present(Z_PresentRequest *, Z_PresentResponse *) {}
    void sr_record(const char *, int, Odr_oid *, Z_RecordComposition *,
                   Z_NamePlusRecord *npr, Z_Records *)
    {
        ODR o = odr_encode();
        npr->databaseName = 0;
        npr->which = Z_NamePlusRecord_surrogateDiagnostic;
        npr->u.surrogateDiagnostic =
            zget_DiagRec(o, YAZ_BIB1_SYSTEM_ERROR_IN_PRESENTING_RECORDS,
                         "test");
    }
    void sr_search(Z_SearchRequest *, Z_SearchResponse *res)
    {
        *res->resultCount = 1;
    }
};

class Server : public yazpp_1::Z_Server {
    Records m_records;
public:
    Server(yazpp_1::IPDU_Observable *p) : Z_Server(p) {}
    yazpp_1::IPDU_Observer *sessionNotify(yazpp_1::IPDU_Observable *p, int)
    {
        Server *s = new Server(p);
        s->facility_add(&s->m_records, "records");
        s->timeout(30);
        return s;
    }
    void failNotify() { delete this; }
    void timeoutNotify() { delete this; }
    void connectNotify() {}
};

static void run_server(const char *addr)
{
    alarm(60);
    yazpp_1::SocketManager mgr;
    Server *server = new Server(new yazpp_1::PDU_Assoc(&mgr));
    if (server->server(addr))
        _exit(1);
    while (mgr.processEvent() > 0)
        ;
    _exit(0);
}

static void tst_strings(const char *addr)
{
    try
    {
        ZOOM::connection conn(addr, 0);
        ZOOM::prefixQuery q("@attr 1=4 water");
        ZOOM::resultSet rs(conn, q);
        YAZ_CHECK_EQ(rs.size(), 1);

        YAZ_CHECK(rs.option("no-such-option").empty());

        ZOOM::record rec(rs, 0);
        YAZ_CHECK(rec.render().empty());
        YAZ_CHECK(rec.rawdata().empty());
    }
    catch (ZOOM::exception &e)
    {
        fprintf(stderr, "ZOOM exception: %s\n", e.errmsg().c_str());
        YAZ_CHECK(0);
    }
}

int main(int argc, char **argv)
{
    YAZ_CHECK_INIT(argc, argv);

    char dir[] = "/tmp/yazpp-zoom.XXXXXX";
    YAZ_CHECK(mkdtemp(dir));
    std::string sock = std::string(dir) + "/socket";
    std::string addr = "unix:" + sock;

    pid_t pid = fork();
    if (pid == 0)
        run_server(addr.c_str());
    YAZ_CHECK(pid > 0);
    if (pid > 0)
    {
        struct stat st;
        int i;
        for (i = 0; i < 200 && stat(sock.c_str(), &st); i++)
            usleep(50000);
        YAZ_CHECK(i < 200);
        if (i < 200)
            tst_strings(addr.c_str());
        kill(pid, SIGTERM);
        waitpid(pid, 0, 0);
    }
    unlink(sock.c_str());
    rmdir(dir);
    YAZ_CHECK_TERM;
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
