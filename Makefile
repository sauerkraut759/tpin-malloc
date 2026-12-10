CFLAGS=-g -Wall -Wextra -std=gnu11 -pedantic

SRC_DIR = src
BUILD_DIR = build
OBJECTS = $(BUILD_DIR)/main.o $(BUILD_DIR)/tpin_malloc.o

heap: $(OBJECTS)
	$(CC) $(CFLAGS) -o build/heap $(OBJECTS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c $(SRC_DIR)/tpin_malloc.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f build/heap
