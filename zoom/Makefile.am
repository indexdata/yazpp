# $Header: /home/cvsroot/yaz++/zoom/Makefile.am,v 1.15 2008-02-21 09:43:27 adam Exp $

AM_CXXFLAGS= $(YAZINC) 

if ZOOM
lib_LTLIBRARIES = libzoompp.la
noinst_PROGRAMS = zclient
check_PROGRAMS = test_zoom_strings
TESTS = $(check_PROGRAMS)
endif

libzoompp_la_LDFLAGS=-version-info 6:1:0
LDADD=libzoompp.la $(YAZLALIB)

libzoompp_la_LIBADD = $(YAZLALIB)

mirk_sources = zexcept.cpp zconn.cpp zquery.cpp zrs.cpp zrec.cpp
libzoompp_la_SOURCES = $(mirk_sources) interface.h
pkginclude_HEADERS=zoom.h

BUILT_SOURCES = zoom.h

zclient_SOURCES=zclient.cpp

test_zoom_strings_SOURCES = test_zoom_strings.cpp
test_zoom_strings_CPPFLAGS = -I$(srcdir)/../include
test_zoom_strings_LDADD = libzoompp.la ../src/libyazpp.la $(YAZLALIB)

EXTRA_DIST=master-header README

test: zclient
	./zclient z3950.indexdata.com 210 gils '@and mineral epicenter'

zoom.h: master-header
	rm -f $@
	sed 's/^*	/	/; s/^*/ /' $< > $@
	chmod -w $@

interface.h: master-header
	rm -f $@
	grep -v '^*' $< | sed 's/YAZ_EXPORT //g' > $@
	chmod -w $@
