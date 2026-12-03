# Build and run the pure-logic unit tests (sailscale-status), which need only
# glib + json-c — no ConnMan/Sailfish SDK headers.
#
#   make test

CC      ?= cc
PKG_CFLAGS := $(shell pkg-config --cflags glib-2.0 gobject-2.0 json-c)
PKG_LIBS   := $(shell pkg-config --libs   glib-2.0 gobject-2.0 json-c)

CFLAGS ?= -Wall -Wextra -std=c11 -g
CFLAGS += $(PKG_CFLAGS)

TEST_BIN := sailscale-status-test
SRC      := sailscale-status.c sailscale-status-test.c

$(TEST_BIN): $(SRC) sailscale-status.h
	$(CC) $(CFLAGS) -o $@ $(SRC) $(PKG_LIBS)

.PHONY: test clean
test: $(TEST_BIN)
	./$(TEST_BIN)

clean:
	rm -f $(TEST_BIN)