SHELL := /bin/sh
CC ?= gcc
CPPFLAGS := -D_GNU_SOURCE
CFLAGS := -std=c11 -Wvla -Wextra -Werror -pedantic -O2

PROGRAMS := master alimentazione attivatore atomo console inibitore
COMMON_OBJECT := common.o

.PHONY: all clean test run-auto run-inhibited monitor monitor-test ipc-clean

all: $(PROGRAMS)

$(PROGRAMS): %: %.o $(COMMON_OBJECT)
	$(CC) $(CFLAGS) $^ -o $@

%.o: %.c file.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

run-auto: all
	./master --auto

run-inhibited: all
	./master --auto --inhibitor

monitor:
	python3 monitor/launch.py

monitor-test:
	python3 -m unittest discover -s monitor/tests -v

test: all monitor-test
	./tests/run_scenarios.sh

ipc-clean: master
	./master --cleanup

clean:
	rm -f $(PROGRAMS) *.o
