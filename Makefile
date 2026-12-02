# PlusaChess Makefile — For Termux and Linux
# Portable: standard Linux defaults, Termux honored via $PREFIX / $TMPDIR
CXX ?= clang++
CXXFLAGS := -Wall -Wextra -O2 -std=c++17 -Ithird_party
LDFLAGS := -lpthread

# Respect $TMPDIR when set; fall back to /tmp (Linux) — Termux sets $TMPDIR.
TMPDIR ?= /tmp
export TMPDIR

# Respect $PREFIX when set; fall back to /usr/local (Linux install prefix).
PREFIX ?= /usr/local
export PREFIX

SRC := src/main.cpp src/chess.cpp third_party/ftxui.cpp
OBJ := $(SRC:.cpp=.o)
BIN := plusachess

.PHONY: all run check clean install

all: $(BIN)

$(BIN): $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJ) $(LDFLAGS)

src/%.o: src/%.cpp
	$(CXX) $(CXXFLAGS) -c -o $@ $<

third_party/%.o: third_party/%.cpp
	$(CXX) $(CXXFLAGS) -c -o $@ $<

run: all
	TMPDIR="$(TMPDIR)" ./$(BIN)

check: all
	TMPDIR="$(TMPDIR)" bash tests/smoke.sh
	$(CXX) $(CXXFLAGS) -fsyntax-only src/main.cpp src/chess.cpp

clean:
	rm -f $(OBJ) $(BIN)

install: all
	install -d "$(PREFIX)/bin"
	install -m 0755 $(BIN) "$(PREFIX)/bin/plusachess"