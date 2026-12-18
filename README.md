<div align="center">
	<div style="display: flex; flex-direction: row; align-items: center; justify-content: center; gap: 12px;">
	  <img height="75" src="https://github.com/d3m0n-project/.github/blob/main/icon.png?raw=true" alt="project_icon">
	  <h1>d3m0n os (c) 2026 4re5 group</h1>
	</div>
	<p>
		Official firmware for the d3m0n devices.
	</p>
</div>

<p align="center">
    <a href="https://github.com/d3m0n-project/d3m0n_os/releases/latest"><img alt="Release" src="https://img.shields.io/github/release/d3m0n-project/d3m0n_os.svg?style=flat-square"></a>
	<img src="https://github.com/d3m0n-project/d3m0n_os/actions/workflows/compilation.yml/badge.svg">
  <img src="https://github.com/d3m0n-project/d3m0n_os/actions/workflows/doxygen.yml/badge.svg">
    <a href="https://github.com/d3m0n-project/d3m0n_os/blob/master/LICENSE.md"><img alt="Software License" src="https://img.shields.io/badge/license-GPL3-brightgreen.svg?style=flat-square"></a>
    <a href="https://github.com/d3m0n-project/d3m0n_os/graphs/contributors"><img alt="Contributors" src="https://img.shields.io/github/contributors/d3m0n-project/d3m0n_os"/></a>
</p>


> [!NOTE]
> This project is currently stil under research and developement, global release will start when hardware will be ready for sale.

<!--![d3m0n_ssh](https://github.com/d3m0n-project/d3m0n_os/assets/71982379/c989aebe-c06f-4417-821c-ac0029023d80)-->



> ## Summary
>   1. [Project Overview](#overview)
>   2. [Installation](#installation)
>       - d3m0n cellphone 1 (d3m0n_c1)
>       - d3m0n watch 1 (d3m0n_w1)
>   3. [Configuration](#configure-your-os)
>   4. [SDK Documentation](https://d3m0n.4re5.com/d3m0n_os/)
>   5. [About](#about)
>   6. [Version History](#version-history)
>   7. [Links](#links)



## Overview
This project aims to provide a stable offical firmware for d3m0n devices and help developers to build their own addons.

More info about the main project [here](https://github.com/d3m0n-project).

<details>
  <summary>Latest Build Screenshots</summary>

  <p>1. Emulated Desktop View of d3m0n c1</p>
  <img src="./screenshots/screenshot_C1.png" style="max-width: 800px;">
</details>


## Installation

d3m0n os is available on these devices:
|device name       |build command             |link                                     |supported|
|------------------|--------------------------|-----------------------------------------|---------|
| cellphone 1 (C1) |`make export DEVICE=C1`   | [product link](https://d3m0n.4re5.com/) | ✅     |
| watch 1     (W1) |`make export DEVICE=W1`   | [product link](https://d3m0n.4re5.com/) | 🔴     |


### Flash pre-built image
Just download lastest [release](https://github.com/d3m0n-project/d3m0n_os/releases) and flash it using Balena Etcher
<details>
  <summary>How?</summary>
  <p>- Install <b>BalenaEtcher</b> from <a href="https://etcher.balena.io/#download-etcher">here</a> and select your image file (.img) </p>
  <img style="width: 400px;" src="https://github.com/d3m0n-project/d3m0n_os/assets/71982379/fec65775-27f7-4106-bdbc-fe4f6d366b1d">
  <p>- Select your SD card drive</p>
  <img style="width: 400px;" src="https://github.com/d3m0n-project/d3m0n_os/assets/71982379/239616df-6634-48e5-8bb4-a3b139993d13">
  <p>- And click <b>FLASH</b></p>
</details>

### Build kernel image
To execute this code and build your d3m0n os image (.img), you must execute these commands **line by line** in your linux machine terminal.
```bash
git clone --recurse-submodules https://github.com/d3m0n-project/d3m0n_os.git
cd d3m0n_os
make export DEVICE=C1
```


## Configure your OS

Multiple `Makefile variables` can be overrided in order to allow users to add debug informations, remove features or just change details of their exported firmware.
| Variable name           | Default Value | Description                                               | Usage example                            |
| ----------------------- | ------------- | --------------------------------------------------------- | ---------------------------------------- |
| DEVICE                    | Required for `run` and `export` | Selects `C1` or `W1` and sets the target device          | `make run DEBUG=1 DEVICE=C1`             |
| DEBUG	                  | 0             | If set, switch from real mode to simulation mode          | `make run DEBUG=1 DEVICE=C1`             |
| DEBUG_OUTLINE       	  | 0             | Draws the control outlines                                | `make run DEBUG=1 DEVICE=C1 DEBUG_OUTLINE=1` |
| USE_ADMIN	              | 1             | Use admin rights to compile or make disk                  | `make disk USE_ADMIN=0`                  |
| SHOW_IMAGE_STATUS	      | 0             | Display the loaded images sizes, format...                 | `make run DEBUG=1 DEVICE=C1 SHOW_IMAGE_STATUS=1` |
| TRACK_MEMORY_USAGE	  | 0             | Display the amount of allocated heap bytes                | `make run DEBUG=1 DEVICE=C1 TRACK_MEMORY_USAGE=1` |
| USE_GDB	              | 0             | Launch in debug mode with gdb server                      | `make run DEBUG=1 DEVICE=C1 USE_GDB=1`   |
| BUILD_APPS	          | 1             | Build and loads applications at disk creation             | `make run DEBUG=1 DEVICE=C1 BUILD_APPS=0` |
| GPU_ACCELERATION        | 1             | Enable GPU acceleration for `run` and `export`; set to 0 to disable | `make run DEBUG=1 DEVICE=C1 GPU_ACCELERATION=0` / `make export DEVICE=C1 GPU_ACCELERATION=0` |


# d3m0n api

d3m0n operating system contains preinstalled softwares.
[more information here](./applications/)

[example .d3m0n app](./compiler/template/)

## Wallpapers
Wallpapers are located in `/rootfs/wallpapers`. To change it, edit `wallpaper` in d3m0n [config file](#config-file)


## Config file
A configuration file is provided at the disk root [/config](./rootfs/config).
It can be used to modify your system style and behaviour like icons, themes, desktop app...


## Version History

| version      | version name | date      |
|--------------|--------------|-----------|
| 1.0-2.0.99   | outset       | 2023-2026 |
| 2.1-now      | awakening    | 2026-now  |

## Links

&nbsp; | Official Links
---------|-------
Website | [d3m0n.4re5.com](https://d3m0n.4re5.com/)
Discord | [discord.com](http://discord.com/invite/Rfb5ajz7cM)
Subreddit | [r/d3m0nproject](https://www.reddit.com/r/d3m0nproject/)

## Made with ❤️ by 4RE5's devs
<br>
<a href="https://github.com/d3m0n-project/d3m0n_os/graphs/contributors">
  <img src="https://contrib.rocks/image?repo=d3m0n-project/d3m0n_os" />
</a>
