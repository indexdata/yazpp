# This file is part of the yazpp toolkit.
# Copyright (C) Index Data
# See the file LICENSE for details.

# Keep this list in step with check_PROGRAMS in src/Makefile.am.
TEST_PROGRAMS = \
    $(BINDIR)\test_query.exe \
    $(BINDIR)\test_gdu.exe \
    $(BINDIR)\test_server.exe \
    $(BINDIR)\test_cache.exe \
    $(BINDIR)\test_limits.exe \
    $(BINDIR)\test_reconnect.exe \
    $(BINDIR)\test_socket_manager.exe \
    $(BINDIR)\test_decode_log.exe \
    $(BINDIR)\test_ir_assoc.exe

# Build the applications first to make their runtime DLLs available to tests.
testprog: all $(TEST_PROGRAMS)

$(TEST_PROGRAMS): $(YAZPP_IMPLIB) $(WINDIR)\tests.mak

{$(SRCDIR)}.cpp{$(BINDIR)}.exe:
	$(CPP) $(COPT) $<
	$(LINK_PROGRAM) $(OBJDIR)\$(@B).obj /out:$@

# Run from src/ to match Automake's working directory. The runner reports
# every failure, including crashes and missing DLLs, and returns failure.
check: testprog
	"$(TCL)" "$(WINDIR)\run-tests.tcl" "$(SRCDIR)" $(TEST_PROGRAMS)

test: check
