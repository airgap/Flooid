#!/bin/bash
# setup.sh - Install prerequisites for Tidebreaker (Raylib + C++)

echo "--- Installing Build Tools and Raylib Dependencies ---"

# Update package lists
sudo apt-get update

# Install compiler and build tools
sudo apt-get install -y build-essential git cmake

# Install Raylib dependencies (X11, OpenGL, ALSA, etc.)
sudo apt-get install -y \
    libasound2-dev \
    libmesa-dev \
    libglu1-mesa-dev \
    libx11-dev \
    libxrandr-dev \
    libxi-dev \
    libxcursor-dev \
    libxinerama-dev \
    libxkbcommon-dev

# Attempt to install Raylib development package directly
# Note: On some older distros, you might need to build Raylib from source.
sudo apt-get install -y libraylib-dev

echo "--- Setup Complete ---"
echo "You can now compile the project using:"
echo "g++ main.cpp -lraylib -lGL -lm -lpthread -ldl -lrt -lX11"
