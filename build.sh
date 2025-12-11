#!/bin/bash

# Thermal Capture - Build Script
# Usage: ./build.sh [clean|release|debug|install]

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$SCRIPT_DIR/build"
BUILD_TYPE="${1:-Release}"

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

print_header() {
    echo -e "${BLUE}============================================${NC}"
    echo -e "${BLUE}  Thermal Capture - Build Script${NC}"
    echo -e "${BLUE}============================================${NC}"
    echo ""
}

print_success() {
    echo -e "${GREEN}✓ $1${NC}"
}

print_warning() {
    echo -e "${YELLOW}⚠ $1${NC}"
}

print_error() {
    echo -e "${RED}✗ $1${NC}"
}

print_info() {
    echo -e "${BLUE}→ $1${NC}"
}

# Check dependencies
check_dependencies() {
    print_info "Checking dependencies..."
    
    local missing=0
    
    if ! command -v cmake &> /dev/null; then
        print_error "cmake not found"
        missing=1
    fi
    
    if ! command -v make &> /dev/null; then
        print_error "make not found"
        missing=1
    fi
    
    if ! pkg-config --exists gstreamer-1.0 2>/dev/null; then
        print_error "GStreamer not found"
        missing=1
    fi
    
    if [ $missing -eq 1 ]; then
        echo ""
        print_warning "Missing dependencies. Run:"
        echo "  sudo ./scripts/install_dependencies.sh"
        exit 1
    fi
    
    print_success "All dependencies found"
}

# Clean build
clean_build() {
    print_info "Cleaning build directory..."
    rm -rf "$BUILD_DIR"
    print_success "Build directory cleaned"
}

# Configure and build
do_build() {
    local build_type="$1"
    
    print_info "Build type: $build_type"
    
    # Create build directory
    mkdir -p "$BUILD_DIR"
    cd "$BUILD_DIR"
    
    # Configure
    print_info "Configuring with CMake..."
    cmake .. -DCMAKE_BUILD_TYPE="$build_type"
    
    # Build
    print_info "Building..."
    local num_cores=$(nproc 2>/dev/null || echo 4)
    make -j"$num_cores"
    
    print_success "Build completed"
    
    # Copy config files
    print_info "Copying configuration files..."
    mkdir -p "$BUILD_DIR/config"
    cp -r "$SCRIPT_DIR/config/"* "$BUILD_DIR/config/"
    
    print_success "Configuration files copied"
    
    # Create run script
    create_run_script
    
    # Create output directory
    create_output_dir
}

# Create convenient run script
create_run_script() {
    cat > "$BUILD_DIR/run.sh" << 'RUNSCRIPT'
#!/bin/bash
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CONFIG="${1:-$SCRIPT_DIR/config/capture_config.json}"

echo "Starting Thermal Capture..."
echo "Config: $CONFIG"
echo "Press Ctrl+C to stop"
echo ""

"$SCRIPT_DIR/thermal_capture" -c "$CONFIG" "${@:2}"
RUNSCRIPT
    chmod +x "$BUILD_DIR/run.sh"
    print_success "Created run.sh script"
}

# Create output directories
create_output_dir() {
    local recordings_dir="/home/test/Desktop/thermal_recordings"
    local logs_dir="/home/test/Desktop/thermal_logs"
    
    if [ ! -d "$recordings_dir" ]; then
        mkdir -p "$recordings_dir"
        print_success "Created recordings directory: $recordings_dir"
    else
        print_info "Recordings directory already exists: $recordings_dir"
    fi
    
    if [ ! -d "$logs_dir" ]; then
        mkdir -p "$logs_dir"
        print_success "Created logs directory: $logs_dir"
    else
        print_info "Logs directory already exists: $logs_dir"
    fi
}

# Install to system
do_install() {
    print_info "Installing to system..."
    cd "$BUILD_DIR"
    sudo make install
    print_success "Installation completed"
}

# Show usage
show_usage() {
    echo "Usage: $0 [command]"
    echo ""
    echo "Commands:"
    echo "  (default)   Build in Release mode"
    echo "  release     Build in Release mode"
    echo "  debug       Build in Debug mode"
    echo "  clean       Clean build directory"
    echo "  rebuild     Clean and rebuild"
    echo "  install     Install to system (requires sudo)"
    echo "  help        Show this help"
    echo ""
    echo "After build, run:"
    echo "  cd build && ./run.sh"
    echo ""
}

# Main
print_header

case "${1,,}" in
    clean)
        clean_build
        ;;
    debug)
        check_dependencies
        do_build "Debug"
        ;;
    release|"")
        check_dependencies
        do_build "Release"
        ;;
    rebuild)
        clean_build
        check_dependencies
        do_build "Release"
        ;;
    install)
        if [ ! -d "$BUILD_DIR" ]; then
            check_dependencies
            do_build "Release"
        fi
        do_install
        ;;
    help|-h|--help)
        show_usage
        ;;
    *)
        print_error "Unknown command: $1"
        show_usage
        exit 1
        ;;
esac

echo ""
echo -e "${GREEN}============================================${NC}"
echo -e "${GREEN}  Done!${NC}"
echo -e "${GREEN}============================================${NC}"
echo ""
echo "To run the application:"
echo "  cd build && ./run.sh"
echo ""
echo "Or with custom config:"
echo "  cd build && ./thermal_capture -c /path/to/config.json"
echo ""

