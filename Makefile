CC ?= cc
PYTHON ?= python3
CFLAGS ?= -O2
FLAGS = -std=c99 -Wall -Wextra -Wpedantic -Werror -Iinclude
ZIG ?= zig
CORE = src/pulse.c
HEADER = include/pulse.h
.PHONY: all test check bench web arm

all: build/pulse build/pulse-small chat

build dist:
	mkdir -p $@

build/pulse: $(CORE) src/cli.c $(HEADER) | build
	$(CC) $(FLAGS) $(CFLAGS) $(CORE) src/cli.c -o $@

build/pulse-small: $(CORE) src/cli.c $(HEADER) | build
	$(CC) $(FLAGS) $(CFLAGS) -DPULSE_SMALL $(CORE) src/cli.c -o $@

test: all chat-test language-test sense-test
	$(CC) $(FLAGS) $(CFLAGS) $(CORE) tests/test.c -o build/test
	./build/test
	$(CC) $(FLAGS) $(CFLAGS) -DPULSE_SMALL $(CORE) tests/test.c -o build/test-small
	./build/test-small
	$(CC) $(FLAGS) $(CFLAGS) $(CORE) examples/device.c -o build/device
	./build/device
	sh tests/cli.sh

check: test chat-check
	$(CC) $(FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer $(CORE) tests/test.c -o build/check
	./build/check
	$(CC) $(FLAGS) -DPULSE_SMALL -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer $(CORE) tests/test.c -o build/check-small
	./build/check-small

bench: | build
	$(CC) $(FLAGS) $(CFLAGS) $(CORE) tests/bench.c -o build/bench
	./build/bench
	$(CC) $(FLAGS) $(CFLAGS) -DPULSE_SMALL $(CORE) tests/bench.c -o build/bench-small
	./build/bench-small

web: dist/Pulse.html dist/Pulse-Chat.html dist/Pulse-Pocket.html

dist/Pulse.html: web/index.html web/app.js web/style.css web/digits.bin web/chat.html web/chat.css web/chat.js tools/pack.py build/pulse.wasm build/chat.wasm web/language.js models/Pulse-Language.bin web/study.html web/study.css web/study.js build/study.gz tools/pocket.py data/answers.tsv web/tools.js web/research.js web/learn.js web/route.js web/sense.js web/sense.css models/Route.bin build/sense.wasm web/archive.js web/sync.js web/learn-ui.js web/answers.js | dist
	$(PYTHON) tools/pack.py

build/study.gz: tools/quran_data.py tools/study.py $(wildcard data/quran/*) | build dist
	$(PYTHON) tools/study.py

.PHONY: train-language language-test
train-language: | build dist
	VECLIB_MAXIMUM_THREADS=1 OPENBLAS_NUM_THREADS=1 $(PYTHON) tools/train_language.py

language-test: | build
	$(CC) $(FLAGS) $(CFLAGS) src/language.c tests/language.c -o build/language-test
	$(PYTHON) tests/language.py

dist/Pulse-Chat.html dist/Pulse-Pocket.html: dist/Pulse.html
	@test -f $@ || $(PYTHON) tools/pack.py

build/pulse.wasm: $(CORE) $(HEADER) web/bridge.c | build
	$(WCC) -c $(CORE) -o build/core-wasm.o
	$(WCC) -c web/bridge.c -o build/bridge-wasm.o
	$(ZIG) wasm-ld --no-entry --export-memory --stack-first -z stack-size=4096 --initial-memory=65536 --max-memory=65536 --strip-all build/core-wasm.o build/bridge-wasm.o -o $@

WCC = ZIG_GLOBAL_CACHE_DIR="$(CURDIR)/build/zig-cache" $(ZIG) cc -target wasm32-freestanding $(FLAGS) -Oz -fno-builtin

arm: sense-arm | build
	clang -target arm-none-eabi -mcpu=cortex-m4 -mthumb $(FLAGS) -Oz -ffreestanding -fno-builtin -fstack-usage -c src/language.c -o build/language-arm.o
	clang -target arm-none-eabi -mcpu=cortex-m4 -mthumb $(FLAGS) -Oz -ffreestanding -fno-builtin -fstack-usage -c src/chat.c -o build/chat-arm.o
	clang -target arm-none-eabi -mcpu=cortex-m4 -mthumb $(FLAGS) -DPULSE_SMALL -Oz -ffreestanding -fno-builtin -fstack-usage -c src/chat.c -o build/chat-arm-small.o
	clang -target arm-none-eabi -mcpu=cortex-m4 -mthumb $(FLAGS) -Oz -ffreestanding -fno-builtin -fstack-usage -c $(CORE) -o build/arm.o
	clang -target arm-none-eabi -mcpu=cortex-m4 -mthumb $(FLAGS) -DPULSE_SMALL -Oz -ffreestanding -fno-builtin -fstack-usage -c $(CORE) -o build/arm-small.o

.PHONY: webtest
webtest: all web language-test
	node tests/browser.cjs
	node tests/chat-browser.cjs
	node tests/study-browser.cjs
	node tests/answers.cjs
	node tests/learning.cjs
	node tests/archive.cjs
	node tests/sense.cjs
	node tools/train_route.cjs --check
	$(PYTHON) -B tests/background.py

.PHONY: evaluate
evaluate: | build
	$(CC) $(FLAGS) $(CFLAGS) $(CORE) tests/data.c -o build/evaluate
	$(CC) $(FLAGS) $(CFLAGS) -DPULSE_SMALL $(CORE) tests/data.c -o build/evaluate-small
	gzip -dc "$(DATA)/digits.csv.gz" | build/evaluate digits build/digits.bin build/digits.pulse
	gzip -dc "$(DATA)/digits.csv.gz" | build/evaluate-small digits build/digits-small.bin build/digits-small.pulse
	build/evaluate iris < "$(DATA)/iris.csv"
	build/evaluate-small iris < "$(DATA)/iris.csv"

CHAT = src/chat.c
CHAT_HEADER = include/pulse_chat.h
.PHONY: chat
chat: build/pulse-chat build/pulse-chat-small
build/pulse-chat: $(CHAT) $(CHAT_HEADER) src/chat_cli.c | build
	$(CC) $(FLAGS) $(CFLAGS) $(CHAT) src/chat_cli.c -o $@
build/pulse-chat-small: $(CHAT) $(CHAT_HEADER) src/chat_cli.c | build
	$(CC) $(FLAGS) $(CFLAGS) -DPULSE_SMALL $(CHAT) src/chat_cli.c -o $@

build/chat.wasm: $(CHAT) $(CHAT_HEADER) web/chat_bridge.c | build
	$(WCC) -c $(CHAT) -o build/chat-wasm.o
	$(WCC) -c web/chat_bridge.c -o build/chat-bridge.o
	$(ZIG) wasm-ld --no-entry --export-memory --stack-first -z stack-size=8192 --initial-memory=65536 --max-memory=65536 --strip-all build/chat-wasm.o build/chat-bridge.o -o $@

.PHONY: chat-test chat-check
chat-test: chat
	$(CC) $(FLAGS) $(CFLAGS) -DPULSE_SMALL $(CHAT) examples/chat_device.c -o build/chat-device
	./build/chat-device
	$(CC) $(FLAGS) $(CFLAGS) $(CHAT) tests/chat.c -o build/chat-test
	./build/chat-test
	$(CC) $(FLAGS) $(CFLAGS) -DPULSE_SMALL $(CHAT) tests/chat.c -o build/chat-test-small
	./build/chat-test-small
chat-check: | build
	$(CC) $(FLAGS) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer $(CHAT) tests/chat.c -o build/chat-check
	./build/chat-check
	$(CC) $(FLAGS) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -DPULSE_SMALL $(CHAT) tests/chat.c -o build/chat-check-small
	./build/chat-check-small

.PHONY: data mini cloud background-test
data:
	$(PYTHON) tools/fetch_data.py

mini: build/chat.wasm build/sense.wasm models/Pulse-Language.bin models/Route.bin | dist
	$(PYTHON) tools/pack.py --mini

cloud: mini
	$(PYTHON) tools/cloud.py

background-test:
	$(PYTHON) -B tests/background.py

.PHONY: sense sense-test sense-arm train-route
sense: build/pulse-sense
build/pulse-sense: src/sense.c include/pulse_sense.h src/device.c src/sense_cli.c | build
	$(CC) $(FLAGS) $(CFLAGS) src/sense.c src/device.c src/sense_cli.c -o $@

build/sense.wasm: src/sense.c include/pulse_sense.h web/sense_bridge.c | build
	$(WCC) -c src/sense.c -o build/sense.o
	$(WCC) -c web/sense_bridge.c -o build/sense-bridge.o
	$(ZIG) wasm-ld --no-entry --export-memory --stack-first -z stack-size=4096 --initial-memory=65536 --max-memory=65536 --strip-all build/sense.o build/sense-bridge.o -o $@

sense-test: sense
	$(CC) $(FLAGS) -O1 -fsanitize=address,undefined -fno-omit-frame-pointer src/sense.c tests/sense.c -o build/sense-test
	./build/sense-test
	$(CC) $(FLAGS) $(CFLAGS) src/sense.c examples/sensor.c -o build/sensor
	./build/sensor
	./build/pulse-sense --device

sense-arm: | build
	clang -target arm-none-eabi -mcpu=cortex-m4 -mthumb $(FLAGS) -Oz -ffreestanding -fno-builtin -fstack-usage -c src/sense.c -o build/sense-arm.o
	clang -target arm-none-eabi -mcpu=cortex-m4 -mthumb $(FLAGS) -Oz -ffreestanding -fno-builtin -c examples/sensor.c -o build/sensor-arm.o

train-route:
	node tools/train_route.cjs

TERMINAL_SRC = src/terminal/main.c src/terminal/gru.c src/terminal/generate.c src/terminal/adapt.c src/terminal/reason.c src/terminal/compare.c src/terminal/plan.c src/terminal/inspect.c src/terminal/knowledge.c src/terminal/features.c src/terminal/selector.c src/terminal/reader.c src/sense.c src/device.c src/chat.c
TERMINAL_SRC += src/terminal/bpe.c src/terminal/transformer.c src/terminal/dialogue.c src/terminal/personal.c src/terminal/weights.S src/terminal/conversation.c
TERMINAL_LIBS = -lsqlite3 -lm
ifeq ($(shell uname -s),Darwin)
TERMINAL_LIBS += -framework CoreFoundation -framework CoreGraphics -framework ImageIO -framework Accelerate
endif
.PHONY: terminal terminal-test terminal-study install
terminal: build/pulse-terminal
build/route.h: tools/route_header.py models/Route.bin web/route.js | build
	$(PYTHON) tools/route_header.py
build/reader_weights.h: models/Architecture.json tools/architecture.py tools/reader_header.py tools/train_reader.py models/Reader.bin models/Reader.json | build
	$(PYTHON) -B tools/reader_header.py
build/gru_weights.h: models/PulseGRU.bin models/PulseGRU.json models/PulseWords.txt tools/gru_header.py tools/train_lm.py | build
	$(PYTHON) -B tools/gru_header.py
build/gru_words.h: build/gru_weights.h
	@test -f $@ || $(PYTHON) -B tools/gru_header.py
build/v4_verified.h: models/Pulse4.bin models/Pulse4.bpe models/Pulse4.json tools/v4/verify.py | build
	$(PYTHON) -B tools/v4/verify.py
build/pulse-terminal: $(TERMINAL_SRC) src/terminal/gru.h build/gru_words.h src/terminal/pulse.h src/terminal/reading.h include/pulse_sense.h include/pulse_chat.h build/route.h build/reader_weights.h build/v4_verified.h src/terminal/v4.h | build
	$(CC) $(FLAGS) $(CFLAGS) -Ibuild $(TERMINAL_SRC) $(TERMINAL_LIBS) -o $@
terminal-test: terminal
	$(PYTHON) tests/terminal.py build/pulse-terminal
	$(PYTHON) -B tests/conversation.py build/pulse-terminal
	$(PYTHON) -B tests/v4.py build/pulse-terminal
	$(PYTHON) -B tests/continuation.py build/pulse-terminal
terminal-study:
	$(PYTHON) tools/terminal_study.py
.PHONY: terminal-reader train-reader evaluate-reader improve-reader
terminal-reader:
	$(PYTHON) -B tools/reader_index.py
train-reader:
	$(PYTHON) -B tools/train_reader.py
	$(PYTHON) -B tools/evaluate_reader.py --model build/reader
improve-reader:
	$(PYTHON) -B tools/train_reader.py --resume
	$(PYTHON) -B tools/evaluate_reader.py --model build/improve
evaluate-reader: build/reader_weights.h
	$(PYTHON) -B tools/evaluate_reader.py --base
	$(PYTHON) -B tools/evaluate_reader.py

.PHONY: evolve
evolve: build/route.h build/gru_words.h
	$(PYTHON) -B tools/evolve.py
	$(PYTHON) -B tools/evaluate_reader.py --offline --model build/evolved
	$(PYTHON) -B tools/reader_header.py --model build/evolved --output build/evolved/reader_weights.h
	$(CC) $(FLAGS) $(CFLAGS) -Ibuild/evolved -Ibuild $(TERMINAL_SRC) $(TERMINAL_LIBS) -o build/evolved/pulse
	$(PYTHON) tests/terminal.py build/evolved/pulse
install: terminal
	$(PYTHON) tools/install_terminal.py

.PHONY: terminal-check
terminal-check: terminal-test
	$(PYTHON) -B tests/v4_colab.py
	$(PYTHON) -B tests/reader.py
	$(PYTHON) -B tests/evolution.py
	$(CC) $(FLAGS) -Ibuild -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer $(TERMINAL_SRC) $(TERMINAL_LIBS) -o build/terminal-sanitized
	$(PYTHON) tests/terminal.py build/terminal-sanitized
	$(PYTHON) -B tests/conversation.py build/terminal-sanitized
	$(PYTHON) -B tests/generation.py build/terminal-sanitized
	build/terminal-sanitized --temporary /probe
	build/terminal-sanitized --temporary 'Pip is a bird.'
