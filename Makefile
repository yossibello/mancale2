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

# the same tests with the plain C++ move (no NEON/SSE2)
tests-portable: tests.cpp $(SOURCES) $(HEADERS)
	$(CXX) $(CXXFLAGS) -DMANCALA_PORTABLE tests.cpp $(SOURCES) -o $@ $(LDLIBS)

test: tests tests-portable
	./tests
	./tests-portable

clean:
	rm -f mancala tests tests-portable

.PHONY: all test clean
