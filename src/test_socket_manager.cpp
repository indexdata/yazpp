/* This file is part of the yazpp toolkit.
 * Copyright (C) Index Data
 * See the file LICENSE for details.
 */

/*
 * SocketManager::processEvent must report a persistent yaz_poll error
 * instead of retrying forever. poll fails with EINVAL when nfds exceeds
 * RLIMIT_NOFILE on Linux; the test is skipped where it does not.
 */
#if HAVE_CONFIG_H
#include <config.h>
#endif
#include <yaz/test.h>

#ifndef _WIN32
#include <yazpp/socket-manager.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <sys/resource.h>
#include <unistd.h>

using namespace yazpp_1;

namespace {

const int no_pipes = 4;

class Reader : public ISocketObserver {
public:
    int fd;
    int events;
    Reader() : fd(-1), events(0) {}
    void socketNotify(int event)
    {
        char c;
        if ((event & SOCKET_OBSERVE_READ) && read(fd, &c, 1) == 1)
            events++;
    }
};

bool poll_fails_over_limit(int fds[][2])
{
    struct pollfd p[no_pipes];
    for (int i = 0; i < no_pipes; i++)
    {
        p[i].fd = fds[i][0];
        p[i].events = POLLIN;
        p[i].revents = 0;
    }
    return poll(p, no_pipes, 0) < 0 && errno == EINVAL;
}

}

int main(int argc, char **argv)
{
    YAZ_CHECK_INIT(argc, argv);
    alarm(30);  // a hang in processEvent fails the test

    int fds[no_pipes][2];
    Reader readers[no_pipes];
    SocketManager mgr;
    for (int i = 0; i < no_pipes; i++)
    {
        if (pipe(fds[i]))
        {
            perror("pipe");
            return 1;
        }
        readers[i].fd = fds[i][0];
        mgr.addObserver(fds[i][0], &readers[i]);
        mgr.maskObserver(&readers[i], SOCKET_OBSERVE_READ);
    }

    // Control: an event is delivered.
    YAZ_CHECK(write(fds[0][1], "x", 1) == 1);
    YAZ_CHECK_EQ(mgr.processEvent(), 1);
    YAZ_CHECK_EQ(readers[0].events, 1);

    struct rlimit saved, limit;
    YAZ_CHECK(getrlimit(RLIMIT_NOFILE, &saved) == 0);
    limit = saved;
    limit.rlim_cur = 2;
    YAZ_CHECK(setrlimit(RLIMIT_NOFILE, &limit) == 0);
    bool fails = poll_fails_over_limit(fds);
    if (fails)
        YAZ_CHECK_EQ(mgr.processEvent(), -1);
    YAZ_CHECK(setrlimit(RLIMIT_NOFILE, &saved) == 0);

    // The manager still works once the error is gone.
    YAZ_CHECK(write(fds[1][1], "x", 1) == 1);
    YAZ_CHECK_EQ(mgr.processEvent(), 1);
    YAZ_CHECK_EQ(readers[1].events, 1);

    for (int i = 0; i < no_pipes; i++)
    {
        mgr.deleteObserver(&readers[i]);
        close(fds[i][0]);
        close(fds[i][1]);
    }
    if (!fails)
    {
        printf("poll does not fail over RLIMIT_NOFILE here; skipped\n");
        return 77;
    }
    YAZ_CHECK_TERM;
}
#else
int main(int argc, char **argv)
{
    return 77;   // POSIX poll and rlimits; skipped on Windows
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
