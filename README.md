# BSides Vilnius 2026 Badge

> 🔥This fork builds on the original conference badge firmware, turning its awesome hardware into a platform for fun custom games! Learn more about the games firmware [here](gamebox/README.md), and check out [link](https://bsides-vilnius-badge2026.pages.dev/) to see how the games look and feel. Screenshots of all games are in the [gallery](gamebox/GALLERY.md).

**Want the games?** See [gamebox/README.md](gamebox/README.md) to build the game firmware and load it onto the badge. The rest of this page is about the stock firmware.

![badge-games](./Other/badge.png)

## Prerequisites

You will need a set of tools to compile this code:

1. [STM32CubeMX](https://www.st.com/en/development-tools/stm32cubemx.html) to generate all STM32 related hardware abstraction layer (HAL) code based on settings in the `BSV2026.ioc` file.
2. This project was created using [Visual Studio Code](/Users/vytautas/STM32Cube/BSV2026/Core/README.md) + [STM32CubeIDE for Visual Studio Code extension](https://marketplace.visualstudio.com/items?itemName=stmicroelectronics.stm32-vscode-extension). Alternatively you could use the Eclipse based [STM32CubeIDE](https://www.st.com/en/development-tools/stm32cubeide.html), but it is not supported in this howto.
3. Device Firmware Update (DFU) tools (e.g. [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html)) to write the firmware to the badge via a USB port.

## Generating the code

1. Download the code and submodules:
   ```
   git clone https:///.....
   cd bsv2026
   git submodule update --init --depth=1
   ```
1. Open STM32CubeMX, navigate to `File` > `Load project` and select the `BSV2026.ioc`. Click the "Generate Code" button (top-right).
1. Open the folder in VS Code (with STM32 extensions). It should automagically detect a CMake project and ask a few questions to configure.
1. Build the project - type `CMake: build` in the command palette.

## Flashing

To enter DFU mode, turn on the badge while holding the left-most button pressed (the screen lights up blank).

1. Connect the usb cable to the port marked "power+data".
1. Turn off the badge. Press and hold the left most button, turn the badge on (while holding the button).
1. Open STM32CubeProgrammer, on the top of the right pane; Select USB port; Click connect.
1. Chose the "open file" tab, navigate to `build/Debug` (or `build/Release`) folder and find the `BSV2026.elf` file.
1. Click the "Download" button.
1. Once completed, click on the "Disconnect" button; turn-off & turn-on the badge.

The badge should be alive at this point in time.

## The code

Key areas to start with:

1. `Core/Src/app_threadx.c` - contains the thread entry points:
   1. `lcd_thread_entry` - handles the graphics on the LCD.
   2. `sao_thread_entry` - handles the animations on the simple add-on.
   3. `environ_thread_entry` - reads and displays the temperature/humidity sensor values.
   4. `led_thread_entry` - does the sparkling effect with the leds.
2. `USBX/App/ux_device_cdc_acm.c` - contains the Virtual COM Port application entry point.
3. `Core/Src/main.c` - `handle_button` is handling button debouncing and state changes. It uses `btn_semaphore` to notify the LCD thread about the changes.

Plenty of place for improvements, happy hacking!

## Debugging

The DFU mode does not support debugging. If you aim to debug the code, you will need an [STLink V3](https://www.st.com/en/development-tools/stlink-v3minie.html) and a [tag-connect](https://www.tag-connect.com/product/tc2030-ctx-nl-stdc14-for-use-with-stm32-processors-with-stlink-v3) cable. STM32CubeIDE (VS Code and Eclipse) should detect and allow debugging.

## The circuit

The [circuit diagram](Other/circuit/) is also available if you are interested in how the components are connected together.
