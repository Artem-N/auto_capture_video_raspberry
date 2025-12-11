#!/bin/bash

# Thermal Capture - Dependency Installation Script for Raspberry Pi 5
# Run with: sudo ./install_dependencies.sh

set -e

echo "============================================"
echo "  Thermal Capture - Installing Dependencies"
echo "============================================"
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then
    echo "Please run as root (sudo)"
    exit 1
fi

# Check if running on Raspberry Pi
if ! grep -q "Raspberry Pi" /proc/cpuinfo 2>/dev/null; then
    echo "Warning: This doesn't appear to be a Raspberry Pi"
    read -p "Continue anyway? (y/n) " -n 1 -r
    echo
    if [[ ! $REPLY =~ ^[Yy]$ ]]; then
        exit 1
    fi
fi

echo "Updating package lists..."
apt update

echo ""
echo "Upgrading existing packages..."
apt upgrade -y

echo ""
echo "Installing build tools..."
apt install -y \
    build-essential \
    cmake \
    pkg-config \
    git \
    ninja-build

echo ""
echo "Installing GStreamer core and plugins..."
# Note: On Raspberry Pi OS, gstreamer1.0-v4l2 is included in gstreamer1.0-plugins-good
apt install -y \
    libgstreamer1.0-dev \
    libgstreamer-plugins-base1.0-dev \
    gstreamer1.0-plugins-base \
    gstreamer1.0-plugins-good \
    gstreamer1.0-plugins-bad \
    gstreamer1.0-plugins-ugly \
    gstreamer1.0-libav \
    gstreamer1.0-tools \
    gstreamer1.0-x

# Try to install optional packages (may not exist on all systems)
apt install -y libgstreamer-plugins-bad1.0-dev 2>/dev/null || true
apt install -y gstreamer1.0-gl 2>/dev/null || true

echo ""
echo "Installing V4L2 utilities..."
apt install -y \
    v4l-utils \
    libv4l-dev

echo ""
echo "Installing nlohmann-json..."
apt install -y nlohmann-json3-dev || {
    echo "nlohmann-json3-dev not available, will be fetched by CMake"
}

echo ""
echo "Setting up video group permissions..."
# Get the current user (the one who ran sudo)
ACTUAL_USER="${SUDO_USER:-$USER}"
usermod -a -G video "$ACTUAL_USER" 2>/dev/null || {
    echo "Note: Could not add '$ACTUAL_USER' user to video group"
}

echo ""
echo "============================================"
echo "  Installation Complete!"
echo "============================================"
echo ""
echo "Next steps:"
echo "  1. Log out and log back in (for video group permissions)"
echo "  2. cd to project directory"
echo "  3. mkdir build && cd build"
echo "  4. cmake .. -DCMAKE_BUILD_TYPE=Release"
echo "  5. make -j4"
echo ""
echo "To test your capture device:"
echo "  v4l2-ctl --list-devices"
echo "  gst-launch-1.0 v4l2src device=/dev/video0 ! videoconvert ! autovideosink"
echo ""

