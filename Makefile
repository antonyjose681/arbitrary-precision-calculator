CC       ?= gcc
CFLAGS   ?= -std=c11 -Wall -Wextra -Wpedantic -Werror -O2
CPPFLAGS += -Iinclude

TARGET    := apc
TEST_BIN  := build/test_apc
SAN_BIN   := build/test_apc_san
SAN_APP   := build/apc_san

LIB_SRCS  := src/bignum.c \
             src/addition.c \
             src/subtraction.c \
             src/multiplication.c \
             src/division.c \
             src/modulus.c \
             src/power.c

MAIN_SRC  := src/main.c
TEST_SRC  := tests/test_apc.c

LIB_OBJS  := $(patsubst src/%.c,build/%.o,$(LIB_SRCS))
MAIN_OBJ  := build/main.o

.PHONY: all debug test sanitize clean

all: $(TARGET)

$(TARGET): $(LIB_OBJS) $(MAIN_OBJ)
	$(CC) $(CFLAGS) $^ -o $@

build/%.o: src/%.c include/apc.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build:
	mkdir -p build

debug: CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -Werror -g -O0
debug: clean $(TARGET)

$(TEST_BIN): $(LIB_OBJS) $(TEST_SRC) include/apc.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LIB_OBJS) $(TEST_SRC) -o $@

test: $(TEST_BIN)
	./$(TEST_BIN)

sanitize: | build
	$(CC) $(CPPFLAGS) -std=c11 -Wall -Wextra -Wpedantic -Werror -g -O1 -fsanitize=address,undefined $(LIB_SRCS) $(TEST_SRC) -o $(SAN_BIN)
	./$(SAN_BIN)
	$(CC) $(CPPFLAGS) -std=c11 -Wall -Wextra -Wpedantic -Werror -g -O1 -fsanitize=address,undefined $(LIB_SRCS) $(MAIN_SRC) -o $(SAN_APP)
	./$(SAN_APP) 762345678911232344455522 + 119835485936279949364 > /dev/null
	./$(SAN_APP) 762345678911232344455522 / 119835485936279949364 > /dev/null
	./$(SAN_APP) 123456 ^ 123 > /dev/null

clean:
	rm -rf build $(TARGET) $(TARGET).exe
