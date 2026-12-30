#!/bin/bash

set -e 

cd `dirname $0`

driver_dir=`pwd`

cleanup() {
    echo "Cleaning up..."
    sudo ./aesdchar_unload
    make clean
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP


echo "Building the Driver..."

make

echo "Loading the Driver..."
sudo ./aesdchar_load
echo "Call aesdchar_load done"

read -r -p "Press Enter to Clean..."