#!/bin/bash

# Install Thermal Capture as a systemd service
# Run with: sudo ./install_service.sh

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
SERVICE_FILE="$SCRIPT_DIR/thermal_capture.service"
SERVICE_NAME="thermal_capture"

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

print_success() { echo -e "${GREEN}✓ $1${NC}"; }
print_warning() { echo -e "${YELLOW}⚠ $1${NC}"; }
print_error() { echo -e "${RED}✗ $1${NC}"; }
print_info() { echo -e "${BLUE}→ $1${NC}"; }

echo -e "${BLUE}============================================${NC}"
echo -e "${BLUE}  Thermal Capture - Service Installation${NC}"
echo -e "${BLUE}============================================${NC}"
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then
    print_error "Please run as root (sudo)"
    exit 1
fi

# Check if service file exists
if [ ! -f "$SERVICE_FILE" ]; then
    print_error "Service file not found: $SERVICE_FILE"
    exit 1
fi

# Check if binary exists
BINARY_PATH="$PROJECT_DIR/build/thermal_capture"
if [ ! -f "$BINARY_PATH" ]; then
    print_error "Binary not found: $BINARY_PATH"
    print_info "Please build the project first: ./build.sh"
    exit 1
fi

# Stop service if running
if systemctl is-active --quiet "$SERVICE_NAME" 2>/dev/null; then
    print_info "Stopping existing service..."
    systemctl stop "$SERVICE_NAME"
fi

# Copy service file
print_info "Installing service file..."
cp "$SERVICE_FILE" /etc/systemd/system/

# Reload systemd
print_info "Reloading systemd..."
systemctl daemon-reload

# Enable service
print_info "Enabling service for autostart..."
systemctl enable "$SERVICE_NAME"

# Create log directory
LOG_DIR="/home/test/Desktop/thermal_logs"
mkdir -p "$LOG_DIR"
chown test:test "$LOG_DIR"
print_success "Log directory ready: $LOG_DIR"

# Create recordings directory
REC_DIR="/home/test/Desktop/thermal_recordings"
mkdir -p "$REC_DIR"
chown test:test "$REC_DIR"
print_success "Recordings directory ready: $REC_DIR"

echo ""
print_success "Service installed successfully!"
echo ""
echo "Commands:"
echo "  Start now:      sudo systemctl start $SERVICE_NAME"
echo "  Stop:           sudo systemctl stop $SERVICE_NAME"
echo "  Status:         sudo systemctl status $SERVICE_NAME"
echo "  View logs:      journalctl -u $SERVICE_NAME -f"
echo "  Disable:        sudo systemctl disable $SERVICE_NAME"
echo ""
echo "The service will start automatically on boot (after 30 second delay)"
echo ""

# Ask to start now
read -p "Start service now? (y/n) " -n 1 -r
echo
if [[ $REPLY =~ ^[Yy]$ ]]; then
    print_info "Starting service..."
    systemctl start "$SERVICE_NAME"
    sleep 2
    systemctl status "$SERVICE_NAME" --no-pager
fi

