#!/bin/bash

# Uninstall Thermal Capture systemd service
# Run with: sudo ./uninstall_service.sh

SERVICE_NAME="thermal_capture"

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
BLUE='\033[0;34m'
NC='\033[0m'

print_success() { echo -e "${GREEN}✓ $1${NC}"; }
print_info() { echo -e "${BLUE}→ $1${NC}"; }
print_error() { echo -e "${RED}✗ $1${NC}"; }

echo -e "${BLUE}============================================${NC}"
echo -e "${BLUE}  Thermal Capture - Service Uninstallation${NC}"
echo -e "${BLUE}============================================${NC}"
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then
    print_error "Please run as root (sudo)"
    exit 1
fi

# Stop service if running
if systemctl is-active --quiet "$SERVICE_NAME" 2>/dev/null; then
    print_info "Stopping service..."
    systemctl stop "$SERVICE_NAME"
    print_success "Service stopped"
fi

# Disable service
if systemctl is-enabled --quiet "$SERVICE_NAME" 2>/dev/null; then
    print_info "Disabling service..."
    systemctl disable "$SERVICE_NAME"
    print_success "Service disabled"
fi

# Remove service file
if [ -f "/etc/systemd/system/${SERVICE_NAME}.service" ]; then
    print_info "Removing service file..."
    rm "/etc/systemd/system/${SERVICE_NAME}.service"
    print_success "Service file removed"
fi

# Reload systemd
print_info "Reloading systemd..."
systemctl daemon-reload

echo ""
print_success "Service uninstalled successfully!"
echo ""

