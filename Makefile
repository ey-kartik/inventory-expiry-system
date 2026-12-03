# make        build the app
# make run    build and start it
# make test   run the data structure tests (no raylib needed)
CC      = gcc
CFLAGS  = -std=c99 -Wall -Wextra -O2
RAYLIB  = deps/raylib/src

ifeq ($(OS),Windows_NT)
  APP  = inventory.exe
  LIBS = -lraylib -lopengl32 -lgdi32 -lwinmm -static -mwindows
else ifeq ($(shell uname -s),Darwin)
  APP  = inventory
  LIBS = -lraylib -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo
else
  APP  = inventory
  LIBS = -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
endif

SRC = src/main.c src/gui.c src/inventory.c

all: $(APP)

# downloads and compiles raylib once
$(RAYLIB)/libraylib.a:
	git clone --depth 1 --branch 5.5 https://github.com/raysan5/raylib deps/raylib
	$(MAKE) -C $(RAYLIB) PLATFORM=PLATFORM_DESKTOP CC=$(CC)

$(APP): $(SRC) src/inventory.h $(RAYLIB)/libraylib.a
	$(CC) $(CFLAGS) $(SRC) -I$(RAYLIB) -L$(RAYLIB) $(LIBS) -o $(APP)

run: $(APP)
	./$(APP)

test: src/inventory.c src/inventory.h tests/test_inventory.c
	$(CC) $(CFLAGS) src/inventory.c tests/test_inventory.c -o test_inventory
	./test_inventory

clean:
	rm -f inventory inventory.exe test_inventory test_inventory.exe

.PHONY: all run test clean
