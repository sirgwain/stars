#!/bin/sh
# Install apt packages on a GitHub runner: apt-install.sh [apt options] package...
#
# The runners' default Ubuntu mirror sometimes serves about 130 kB/s, which
# makes a one-minute install take over half an hour. apt falls back to the next
# mirror only on an error, so limit the download time and then drop the slow
# mirror. Only downloads are limited; an interrupted install could break dpkg.
set -eu

# download UPDATE_LIMIT FETCH_LIMIT [apt options] package...
download() {
	update=$1 fetch=$2
	shift 2
	sudo timeout "$update" apt-get update &&
		sudo timeout "$fetch" apt-get install -y --download-only "$@"
}

if ! download "${APT_UPDATE_LIMIT:-60}" "${APT_FETCH_LIMIT:-120}" "$@"; then
	echo "::warning::Package download failed or was too slow; dropping the Azure mirror"
	sudo sed -i '/azure\.archive\.ubuntu\.com/d' /etc/apt/apt-mirrors.txt
	download 180 600 "$@"
fi
sudo apt-get install -y "$@"
