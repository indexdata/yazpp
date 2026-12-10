/* This file is part of the yazpp toolkit.
 * Copyright (C) Index Data
 * See the file LICENSE for details.
 */

/*
 * IR_Assoc must free what it allocates with the matching form of
 * delete. The global allocation functions are replaced here to count
 * scalar and array allocations while an IR_Assoc lives, so a leak or
 * a scalar object freed with delete[] shows up as a count that does
 * not return to zero. It needs no sanitizer.
 */
#if HAVE_CONFIG_H
#include <config.h>
#endif
#include <yazpp/ir-assoc.h>
#include <yazpp/pdu-assoc.h>
#include <yazpp/socket-manager.h>
#include <yaz/test.h>
#include <stdlib.h>
#include <string.h>
#include <new>

using namespace yazpp_1;

static bool counting = false;
static long scalar_live = 0;
static long array_live = 0;

static void *count_alloc(size_t n, long *live)
{
    void *p = malloc(n ? n : 1);
    if (!p)
        throw std::bad_alloc();
    if (counting)
        (*live)++;
    return p;
}

static void count_free(void *p, long *live)
{
    if (!p)
        return;
    if (counting)
        (*live)--;
    free(p);
}

void *operator new(size_t n) { return count_alloc(n, &scalar_live); }
void *operator new[](size_t n) { return count_alloc(n, &array_live); }
void operator delete(void *p) noexcept { count_free(p, &scalar_live); }
void operator delete[](void *p) noexcept { count_free(p, &array_live); }
void operator delete(void *p, size_t) noexcept
{
    count_free(p, &scalar_live);
}
void operator delete[](void *p, size_t) noexcept
{
    count_free(p, &array_live);
}

class Client : public IR_Assoc {
public:
    Client(IPDU_Observable *p) : IR_Assoc(p) {}
    void connectNotify() {}
    void failNotify() {}
    void timeoutNotify() {}
    IPDU_Observer *sessionNotify(IPDU_Observable *, int) { return 0; }
};

/* Run f on a fresh Client and check that every allocation is freed
   with the form of delete that matches its new. */
static void check_balanced(void (*f)(Client *))
{
    SocketManager mgr;
    scalar_live = array_live = 0;
    counting = true;
    Client *c = new Client(new PDU_Assoc(&mgr));
    f(c);
    delete c;
    counting = false;
    YAZ_CHECK_EQ(scalar_live, 0);
    YAZ_CHECK_EQ(array_live, 0);
}

static void use_nothing(Client *)
{
}

static void use_element_set_name(Client *c)
{
    c->set_elementSetName("F");
    const char *esn = 0;
    c->get_elementSetName(&esn);
    YAZ_CHECK(esn && !strcmp(esn, "F"));
}

static void use_database_names(Client *c)
{
    c->set_databaseNames("a+b c", "+ ");
    int num = 0;
    char **list = 0;
    c->get_databaseNames(&num, &list);
    YAZ_CHECK_EQ(num, 3);
    if (num == 3)
        YAZ_CHECK(!strcmp(list[0], "a") && !strcmp(list[2], "c"));
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    /* The library is a DLL that does not use the allocation functions
       replaced here, so the counts would not see its allocations. */
    return 77;
#else
    YAZ_CHECK_INIT(argc, argv);
    check_balanced(use_nothing);
    check_balanced(use_element_set_name);
    check_balanced(use_database_names);
    YAZ_CHECK_TERM;
#endif
}
/*
 * Local variables:
 * c-basic-offset: 4
 * c-file-style: "Stroustrup"
 * indent-tabs-mode: nil
 * End:
 * vim: shiftwidth=4 tabstop=8 expandtab
 */
