#!/bin/bash

# Test script for thermal camera capture
# Usage: ./test_capture.sh [device]

DEVICE=${1:-/dev/video0}

echo "============================================"
echo "  Thermal Capture - Device Test"
echo "============================================"
echo ""

# Check if device exists
if [ ! -e "$DEVICE" ]; then
    echo "Error: Device $DEVICE not found"
    echo ""
    echo "Available video devices:"
    ls -la /dev/video* 2>/dev/null || echo "  No video devices found"
    exit 1
fi

echo "Device: $DEVICE"
echo ""

# Show device info
echo "--- Device Information ---"
v4l2-ctl -d "$DEVICE" --info 2>/dev/null || echo "Could not get device info"
echo ""

# Show supported formats
echo "--- Supported Formats ---"
v4l2-ctl -d "$DEVICE" --list-formats-ext 2>/dev/null || echo "Could not list formats"
echo ""

# Show current settings
echo "--- Current Settings ---"
v4l2-ctl -d "$DEVICE" --get-fmt-video 2>/dev/null || echo "Could not get format"
echo ""

# Test capture with GStreamer
echo "--- Testing GStreamer Capture ---"
echo "Running 5-second capture test..."
echo "Command: gst-launch-1.0 v4l2src device=$DEVICE num-buffers=150 ! fakesink"
echo ""

timeout 10 gst-launch-1.0 v4l2src device="$DEVICE" num-buffers=150 ! fakesink 2>&1

if [ $? -eq 0 ]; then
    echo ""
    echo "✓ Capture test PASSED"
else
    echo ""
    echo "✗ Capture test FAILED"
    echo ""
    echo "Troubleshooting:"
    echo "  1. Check device permissions: ls -la $DEVICE"
    echo "  2. Add user to video group: sudo usermod -a -G video \$USER"
    echo "  3. Check dmesg for errors: dmesg | tail -20"
fi

echo ""
echo "--- Hardware Encoder Test ---"
echo "Testing V4L2 H.264 encoder..."

if v4l2-ctl --list-devices 2>/dev/null | grep -qi "codec\|encoder"; then
    echo "✓ Hardware encoder found"
else
    echo "⚠ Hardware encoder not detected"
    echo "  Software encoding will be used"
fi

echo ""
echo "============================================"
echo "  Test Complete"
echo "============================================"

