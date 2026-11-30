CC ?= cc
CFLAGS ?= -O2 -g
PLATFORM_FLAGS = -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64
WARNINGS = -Wall -Wextra -Wpedantic
LDLIBS ?= -ljson-c

.PHONY: all check check-metrics clean

all: hwmoniter

hwmoniter: main.c hwmoniter.c socket_server.c toJson.c hwmoniter.h socket_server.h toJson.h
	$(CC) $(PLATFORM_FLAGS) $(CPPFLAGS) $(CFLAGS) $(WARNINGS) -std=c11 $(LDFLAGS) -o $@ $(filter %.c,$^) $(LDLIBS)

tests/metrics: tests/metrics.c hwmoniter.c toJson.c hwmoniter.h toJson.h
	$(CC) $(PLATFORM_FLAGS) $(CPPFLAGS) $(CFLAGS) $(WARNINGS) -UNDEBUG -std=c11 -I. $(LDFLAGS) -o $@ $(filter %.c,$^) $(LDLIBS)

check-metrics: tests/metrics
	./tests/metrics

check: hwmoniter check-metrics
	python3 tests/smoke.py

clean:
	$(RM) hwmoniter tests/metrics
