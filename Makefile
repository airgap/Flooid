# Makefile for Tidebreaker (Raylib + C++)

# Detection
UNAME_S := $(shell uname -s)

# Paths
ifeq ($(UNAME_S),Darwin)
    # macOS (Homebrew default path)
    RAYLIB_PATH = /opt/homebrew
    INCLUDE_PATH = -I$(RAYLIB_PATH)/include
    LIB_PATH = -L$(RAYLIB_PATH)/lib
    LDFLAGS = $(LIB_PATH) -lraylib -framework CoreVideo -framework IOKit -framework Cocoa -framework GLUT -framework OpenGL
else
    # Linux (Original settings)
    RAYLIB_PATH = vendor/raylib/src
    INCLUDE_PATH = -I$(RAYLIB_PATH) -I$(RAYLIB_PATH)/external/glfw/include
    LIB_PATH = -L$(RAYLIB_PATH)
    LDFLAGS = $(LIB_PATH) -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
endif

CXX = g++
CXXFLAGS = -std=c++17 -O3 -Wall $(INCLUDE_PATH) -D_DEFAULT_SOURCE

TARGET = tidebreaker
SRC = main.cpp FluidSim.cpp Hero.cpp Globals.cpp

all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)

run: all
	./$(TARGET)
