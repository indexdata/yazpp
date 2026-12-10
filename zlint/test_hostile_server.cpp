/* This file is part of the yazpp toolkit.
 * Copyright (C) Index Data
 * See the file LICENSE for details.
 */

/*
 * Server for test_records.sh. Every search reports one hit, and every
 * search and present returns one record of the shape given by mode:
 *   ok     database record with a USMARC direct-reference
 *   nooid  database record without a direct-reference
 *   frag   startingFragment instead of a database record
 * The server exits after a minute in case the test script fails.
 */
#if HAVE_CONFIG_H
#include <config.h>
#endif
#include <yazpp/z-server.h>
#include <yazpp/pdu-assoc.h>
#include <yazpp/socket-manager.h>
#include <yaz/oid_db.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

using namespace yazpp_1;

static const char *mode = "ok";

static void make_record(ODR o, Z_NamePlusRecord *npr)
{
    npr->databaseName = 0;
    if (!strcmp(mode, "frag"))
    {
        Z_FragmentSyntax *f = (Z_FragmentSyntax *) odr_malloc(o, sizeof(*f));
        f->which = Z_FragmentSyntax_notExternallyTagged;
        f->u.notExternallyTagged = odr_create_Odr_oct(o, "AAAA", 4);
        npr->which = Z_NamePlusRecord_startingFragment;
        npr->u.startingFragment = f;
        return;
    }
    const char *marc = "00026nam  2200025   4500\x1e\x1d";
    Z_External *e = (Z_External *) odr_malloc(o, sizeof(*e));
    memset(e, 0, sizeof(*e));
    e->which = Z_External_octet;
    e->u.octet_aligned = odr_create_Odr_oct(o, marc, strlen(marc));
    if (strcmp(mode, "nooid"))
        e->direct_reference = odr_oiddup(o, yaz_oid_recsyn_usmarc);
    npr->which = Z_NamePlusRecord_databaseRecord;
    npr->u.databaseRecord = e;
}

class Records : public Yaz_Facility_Retrieval {
public:
    int sr_init(Z_InitRequest *, Z_InitResponse *) { return 1; }
    void sr_present(Z_PresentRequest *, Z_PresentResponse *) {}
    void sr_record(const char *, int, Odr_oid *, Z_RecordComposition *,
                   Z_NamePlusRecord *npr, Z_Records *)
    {
        make_record(odr_encode(), npr);
    }
    void sr_search(Z_SearchRequest *, Z_SearchResponse *res)
    {
        ODR o = odr_encode();
        Z_NamePlusRecord *npr =
            (Z_NamePlusRecord *) odr_malloc(o, sizeof(*npr));
        make_record(o, npr);
        Z_NamePlusRecordList *list =
            (Z_NamePlusRecordList *) odr_malloc(o, sizeof(*list));
        list->num_records = 1;
        list->records = (Z_NamePlusRecord **) odr_malloc(o, sizeof(npr));
        list->records[0] = npr;
        res->records = (Z_Records *) odr_malloc(o, sizeof(*res->records));
        res->records->which = Z_Records_DBOSD;
        res->records->u.databaseOrSurDiagnostics = list;
        *res->resultCount = 1;
        *res->numberOfRecordsReturned = 1;
    }
};

class Server : public Z_Server {
    Records m_records;
public:
    Server(IPDU_Observable *p) : Z_Server(p) {}
    IPDU_Observer *sessionNotify(IPDU_Observable *p, int)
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

int main(int argc, char **argv)
{
    if (argc != 3)
    {
        fprintf(stderr, "usage: %s address ok|nooid|frag\n", argv[0]);
        return 1;
    }
    mode = argv[2];
    alarm(60);
    SocketManager mgr;
    Server *server = new Server(new PDU_Assoc(&mgr));
    if (server->server(argv[1]))
    {
        fprintf(stderr, "%s: cannot listen on %s\n", argv[0], argv[1]);
        return 1;
    }
    while (mgr.processEvent() > 0)
        ;
    delete server;
    return 0;
}
/*
 * Local variables:
 * c-basic-offset: 4
 * c-file-style: "Stroustrup"
 * indent-tabs-mode: nil
 * End:
 * vim: shiftwidth=4 tabstop=8 expandtab
 */
