/* This file is part of the yazpp toolkit.
 * Copyright (C) Index Data
 * See the file LICENSE for details.
 */

#if HAVE_CONFIG_H
#include <config.h>
#endif
#include <stdlib.h>
#include <yazpp/z-query.h>
#include <yaz/test.h>
#include <yaz/log.h>
#include <yaz/querytowrbuf.h>
#include <string.h>

using namespace yazpp_1;

int tst1(const char *query_str_in, const char *query_expected)
{
    Yaz_Z_Query q;

    q = query_str_in;

    Yaz_Z_Query q2;

    q2 = q;

    char query_str_out[100];
    q2.print(query_str_out, sizeof(query_str_out)-1);

    if (strcmp(query_str_out, query_expected))
    {
        yaz_log(YLOG_LOG, "query mismatch out=%s expected=%s",
                query_str_out, query_expected);
        return 0;
    }
    return 1;
}

void tst_print_sizes()
{
    Yaz_Z_Query q;
    YAZ_CHECK(q.set_rpn("x") > 0);

    // A zero-sized buffer is left untouched, as is the memory after it.
    struct {
        char buf[4];
        char canary[60];
    } s;
    memset(&s, 'Z', sizeof(s));
    q.print(s.buf, 0);
    int intact = 1;
    for (size_t i = 0; i < sizeof(s); i++)
        if (((char *) &s)[i] != 'Z')
            intact = 0;
    YAZ_CHECK(intact);

    char out[5];
    q.print(out, sizeof(out));
    YAZ_CHECK(!strcmp(out, "RPN "));
    q.print(out, 1);
    YAZ_CHECK(!strcmp(out, ""));
}

void tst_get_Z_Query_lifetime()
{
    Yaz_Z_Query q;
    YAZ_CHECK(q.set_rpn("@and a b") > 0);
    Z_Query *z = q.get_Z_Query();
    YAZ_CHECK(z);
    if (!z)
        return;
    // Neither print nor set_rpn may invalidate z.
    char out[100];
    q.print(out, sizeof(out));
    YAZ_CHECK(q.set_rpn("@or cccccccc dddddddd") > 0);
    q.print(out, sizeof(out));
    YAZ_CHECK(!strcmp(out, "RPN @attrset Bib-1 @or cccccccc dddddddd"));

    WRBUF w = wrbuf_alloc();
    yaz_query_to_wrbuf(w, z);
    YAZ_CHECK(!strcmp(wrbuf_cstr(w), "RPN @attrset Bib-1 @and a b"));
    wrbuf_destroy(w);
}

void tst_copy_empty()
{
    Yaz_Z_Query empty;
    Yaz_Z_Query copy(empty);
    YAZ_CHECK(copy.get_Z_Query() == 0);
    char out[10];
    strcpy(out, "garbage");
    copy.print(out, sizeof(out));
    YAZ_CHECK(!strcmp(out, ""));
    YAZ_CHECK(!copy.match(&empty));
}

int main(int argc, char **argv)
{
    YAZ_CHECK_INIT(argc, argv);
    YAZ_CHECK(tst1("", ""));
    YAZ_CHECK(tst1("x", "RPN @attrset Bib-1 x"));
    YAZ_CHECK(tst1("@and a b", "RPN @attrset Bib-1 @and a b"));
    tst_print_sizes();
    tst_get_Z_Query_lifetime();
    tst_copy_empty();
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

