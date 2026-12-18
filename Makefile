CXX      ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
LDLIBS   += -pthread

SOURCES = board.cpp search.cpp
HEADERS = board.h search.h

all: mancala

mancala: Mancala.cpp $(SOURCES) $(HEADERS)
	$(CXX) $(CXXFLAGS) Mancala.cpp $(SOURCES) -o $@ $(LDLIBS)

tests: tests.cpp $(SOURCES) $(HEADERS)
	$(CXX) $(CXXFLAGS) tests.cpp $(SOURCES) -o $@ $(LDLIBS)

test: tests
	./tests

clean:
	rm -f mancala tests

.PHONY: all test clean
