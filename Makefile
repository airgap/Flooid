# Makefile for Tidebreaker (Raylib + C++)

# Paths
RAYLIB_PATH = vendor/raylib/src
INCLUDE_PATH = -I$(RAYLIB_PATH) -I$(RAYLIB_PATH)/external/glfw/include
LIB_PATH = -L$(RAYLIB_PATH)

CXX = g++
CXXFLAGS = -std=c++17 -O3 -Wall $(INCLUDE_PATH) -D_DEFAULT_SOURCE
LDFLAGS = $(LIB_PATH) -lraylib -lGL -lm -lpthread -ldl -lrt -lX11

TARGET = tidebreaker
SRC = main.cpp

all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)

run: all
	./$(TARGET)
