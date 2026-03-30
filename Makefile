CC = gcc
CFLAGS = -Wall -Wextra -Iinclude -DPLATFORM_POSIX -O2
SRCS = src/agent.c src/sim.c
TARGET = build/edge-agent-sim

.PHONY: all sim clean run

all: sim

sim: $(TARGET)

$(TARGET): $(SRCS) include/agent.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET)

run: $(TARGET)
	./$(TARGET) --interval 3000

clean:
	rm -rf build
