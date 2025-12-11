# Thermal Camera Video Capture for Raspberry Pi 5

High-performance video capture application for thermal cameras connected via analog-to-digital converter. Optimized for drone use with automatic file splitting and disk space monitoring.

## Features

- **Low-latency capture** using GStreamer
- **Auto file splitting** - creates new file every 5 minutes (configurable)
- **Disk space monitoring** - stops when storage is low
- **Auto-restart** on failure via systemd
- **Latency logging** for performance analysis

## Requirements

- Raspberry Pi 5 (or 4)
- Raspberry Pi OS (64-bit)
- Thermal camera with analog output + capture card

## Quick Install

```bash
# 1. Install dependencies
sudo apt update
sudo apt install -y build-essential cmake pkg-config \
    libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev \
    gstreamer1.0-plugins-base gstreamer1.0-plugins-good \
    gstreamer1.0-plugins-bad gstreamer1.0-plugins-ugly \
    gstreamer1.0-tools nlohmann-json3-dev v4l-utils

# 2. Build
chmod +x build.sh
./build.sh

# 3. Run manually
cd build
./run.sh
```

## Auto-Start on Boot

```bash
# Install as system service
sudo ./scripts/install_service.sh

# Service commands
sudo systemctl start thermal_capture   # Start now
sudo systemctl stop thermal_capture    # Stop
sudo systemctl status thermal_capture  # Check status
journalctl -u thermal_capture -f       # View logs
```

## Configuration

Edit `build/config/capture_config.json`:

```json
{
    "video_capture": {
        "device": "/dev/video0",
        "width": 640,
        "height": 480,
        "framerate": 25
    },
    "output": {
        "directory": "/home/test/Desktop/thermal_recordings",
        "bitrate": 2000000,
        "max_file_duration_seconds": 300,
        "min_free_space_mb": 500
    }
}
```

| Parameter | Description |
|-----------|-------------|
| `device` | Video capture device |
| `bitrate` | Video quality (2000000 = 2 Mbps) |
| `max_file_duration_seconds` | Split files every N seconds |
| `min_free_space_mb` | Stop recording if less than N MB free |

## Output Files

```
thermal_recordings/
├── thermal_capture_20251211_100000_0000.mkv
├── thermal_capture_20251211_100000_0001.mkv
└── thermal_capture_20251211_100000_0002.mkv

thermal_logs/
├── capture_20251211_100000.log
└── latency_20251211_100000.csv
```

## Storage Estimates

| SD Card | Recording Time |
|---------|----------------|
| 32 GB | ~35 hours |
| 64 GB | ~70 hours |
| 128 GB | ~140 hours |

## Troubleshooting

```bash
# Check available video devices
v4l2-ctl --list-devices

# Test camera
gst-launch-1.0 v4l2src device=/dev/video0 ! videoconvert ! autovideosink

# View service logs
journalctl -u thermal_capture -n 100 --no-pager
```

## Uninstall Service

```bash
sudo ./scripts/uninstall_service.sh
```
