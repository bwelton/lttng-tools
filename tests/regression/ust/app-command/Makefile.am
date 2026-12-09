# SPDX-License-Identifier: GPL-2.0-only

AM_CPPFLAGS += -I$(srcdir)

noinst_PROGRAMS = live_app_command
live_app_command_SOURCES = live_app_command.c live_app_tp.h
live_app_command_LDADD = $(UST_LIBS) $(DL_LIBS)

noinst_SCRIPTS = test_app_command run_live_test.py
EXTRA_DIST = test_app_command run_live_test.py

all-local:
	@if [ x"$(srcdir)" != x"$(builddir)" ]; then \
		for script in $(EXTRA_DIST); do \
			cp -f $(srcdir)/$$script $(builddir); \
		done; \
	fi

clean-local:
	@if [ x"$(srcdir)" != x"$(builddir)" ]; then \
		for script in $(EXTRA_DIST); do \
			rm -f $(builddir)/$$script; \
		done; \
	fi
