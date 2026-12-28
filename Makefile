# PlusaChess Makefile — For Termux and Linux
# Portable: standard Linux defaults, Termux honored via $PREFIX / $TMPDIR
# -include $(DEP) pulls object rules in before `all`, so a bare `make` would
# otherwise aim at src/main.o; pin the default goal to the binary.
.DEFAULT_GOAL := all
CXX ?= clang++
CXXFLAGS := -Wall -Wextra -O2 -std=c++17 -MMD -MP -Ithird_party
LDFLAGS := -lpthread

# Respect $TMPDIR when set; fall back to /tmp (Linux) — Termux sets $TMPDIR.
TMPDIR ?= /tmp
export TMPDIR
WEB_PORT ?= 8080

# Respect $PREFIX when set; fall back to /usr/local (Linux install prefix).
PREFIX ?= /usr/local
export PREFIX

SRC := src/main.cpp src/chess.cpp third_party/ftxui.cpp
OBJ := $(SRC:.cpp=.o)
DEP := $(OBJ:.o=.d)
BIN := plusachess

-include $(DEP)

.PHONY: all run check clean install engine web

all: $(BIN)

$(BIN): $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJ) $(LDFLAGS)

src/%.o: src/%.cpp
	$(CXX) $(CXXFLAGS) -c -o $@ $<

third_party/%.o: third_party/%.cpp
	$(CXX) $(CXXFLAGS) -c -o $@ $<

run: all
	TMPDIR="$(TMPDIR)" ./$(BIN)

# Fetch the official Stockfish binary for this machine into engines/<platform>/
# (gitignored; unmodified upstream build, sha256-pinned — scripts/fetch-engine.sh).
# Optional: Pass & Play and the rules never need it; vs Stockfish does.
engine:
	@bash scripts/fetch-engine.sh

check: all
	TMPDIR="$(TMPDIR)" bash tests/smoke.sh
	$(CXX) $(CXXFLAGS) -fsyntax-only src/main.cpp src/chess.cpp

web:
	@echo "Serving PlusaChess Web at http://localhost:$(WEB_PORT)/  (Ctrl-C stops)"
	python3 -m http.server $(WEB_PORT) --bind 127.0.0.1

clean:
	rm -f $(OBJ) $(DEP) $(BIN)

install: all
	install -d "$(PREFIX)/bin"
	install -m 0755 $(BIN) "$(PREFIX)/bin/plusachess"
	@m=$$(uname -m); a=0; [ -x /system/bin/sh ] && a=1; \
	case "$$PREFIX" in */com.termux/*) a=1;; esac; \
	case $$m in \
	  aarch64|arm64) p=$$([ $$a = 1 ] && echo android-aarch64 || echo linux-aarch64);; \
	  x86_64|amd64) p=linux-x86-64;; \
	  armv7l|armv8l) p=$$([ $$a = 1 ] && echo android-armv7l || echo "");; \
	  *) p="";; \
	esac; \
	if [ -n "$$p" ] && [ -x "engines/$$p/stockfish" ]; then \
	  install -d "$(PREFIX)/lib/plusachess"; \
	  install -m 0755 "engines/$$p/stockfish" "$(PREFIX)/lib/plusachess/stockfish"; \
	  echo "installed engine -> $(PREFIX)/lib/plusachess/stockfish"; \
	fi