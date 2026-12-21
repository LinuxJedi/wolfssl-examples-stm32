# wolfDemo PSA Crypto benchmark: Mbed TLS and wolfPSA on Zephyr

Zephyr's PSA Crypto API comes from Mbed TLS unless it is told otherwise.
[wolfPSA](https://github.com/wolfSSL/wolfpsa) is the PSA Crypto API on
wolfCrypt, and it is a Zephyr module that takes the place of Mbed TLS as
the PSA Crypto provider.

This demo is one Zephyr application that only calls the PSA Crypto API. It
is built three times and all three builds go on the wolfDemo board
(STM32U585, Cortex-M33 at 160 MHz):

1. **Mbed TLS**, as Zephyr has it.
2. **wolfPSA**, with wolfCrypt's assembly for the Cortex-M.
3. **wolfPSA HW**, the same with the AES and HASH hardware of the STM32
   through wolfCrypt's STM32 port.

They take turns: Mbed TLS runs the benchmark, the board resets, wolfPSA runs
the same benchmark, then wolfPSA with the hardware runs the part of it that
the hardware is for, and round again. A lap takes a little under three
minutes.

It shows two things:

- **Moving off Mbed TLS is three lines of configuration.** The application
  source is the same for every build, see [The move](#the-move).
- **What you get for it.** RSA 4 to 5 times faster, ECDSA and ECDH on P-256
  4 to 14 times, X25519 over 16 times, SHA-3 three times, and Ed25519, ML-KEM
  and ML-DSA, which Mbed TLS in Zephyr does not have through PSA at all. See
  [Results](#results).

The hardware build adds AES-CBC and AES-GCM at about three times the speed
of Mbed TLS in software, and SHA-256 at nearly twelve times. Read
[Hardware crypto](#hardware-crypto) before making much of that one: Mbed TLS
can be given the same hardware.

The board needs no displays for this. The results go to the UART on the
USB-C port (115200 8N1) and each one makes the wolf bark on the LED bars.
[bench_dash.py](../bench_dash.py) on a laptop or a Pi shows them side by
side as they come in.

## Quick start

You need:

- A wolfDemo board, a USB-C cable, and an ST-LINK or J-Link on its SWD
  connector
- `arm-none-eabi-gcc`, the same as for the other wolfDemo examples
- CMake 3.20.5 or newer, Ninja, Python 3.12 or newer, git and OpenOCD

```
# macOS
brew install cmake ninja python openocd
brew install --cask gcc-arm-embedded

# Debian / Ubuntu
sudo apt install cmake ninja-build python3-venv git openocd gcc-arm-none-eabi
```

Then, in this directory:

```
make setup      # once: downloads Zephyr, wolfSSL and wolfPSA, about 2.3 GB
make            # the three builds, as build/psa-bench.hex
make flash      # OpenOCD with an ST-LINK
```

With a J-Link: `make flash OPENOCD_INTERFACE=jlink`.

`make setup` makes a Zephyr workspace in `~/zephyr-wolfdemo`, with its own
Python environment, and touches nothing else. To have it somewhere else set
`ZEPHYR_WS` for every `make`, or export it:

```
export ZEPHYR_WS=/path/to/workspace
```

To see the results, either open the UART in any terminal at 115200 baud, or
run the dashboard:

```
pip3 install pygame pyserial
python3 ../bench_dash.py /dev/ttyUSB0 --window 1280x720
```

The port is `/dev/ttyUSB0` on Linux, `/dev/cu.usbserial-*` on macOS and a
COM port on Windows. Without `--window` it fills the screen. The tiles under
the speedometer are the builds for the algorithm that has just been
measured, with how many times faster than Mbed TLS each wolfPSA build is,
or "not available" where Mbed TLS has nothing. The comparison needs a run of each, so it is complete
after the first lap. There is more about the dashboard in the
[examples README](../README.md#bench_dashpy).

## The move

The application is [src/psa_bench.c](src/psa_bench.c): calls to
`psa_cipher_*()`, `psa_aead_*()`, `psa_hash_*()`, `psa_mac_*()`,
`psa_sign_hash()`, `psa_raw_key_agreement()` and so on, with no header of
wolfSSL, Mbed TLS or Zephyr in it. Every build compiles the same file.

With Mbed TLS, [mbedtls.conf](mbedtls.conf):

```
CONFIG_PSA_CRYPTO_PROVIDER_MBEDTLS=y
CONFIG_PSA_WANT_ALG_...=y           # one for each algorithm
```

With wolfPSA, [wolfpsa.conf](wolfpsa.conf):

```
CONFIG_WOLFSSL=y
CONFIG_PSA_CRYPTO_PROVIDER_CUSTOM=y
CONFIG_WOLFPSA_AES_FAST=y           # optional, see below
```

and the two modules in the west manifest, [west.yml](west.yml):

```
    - name: wolfssl
      remote: wolfssl
      path: modules/crypto/wolfssl
    - name: wolfpsa
      remote: wolfssl
      path: modules/crypto/wolfpsa
```

wolfPSA works out which PSA algorithms there are from the wolfCrypt
configuration, so there is no list of `PSA_WANT` options to keep. wolfCrypt
is configured with a settings file,
[src/user_settings.h](src/user_settings.h), which here turns on wolfCrypt's
assembly. wolfPSA has one to start from, `zephyr/user_settings_example.h`.

The STM32 hardware is four more lines in that settings file
(`WOLFSSL_STM32U5`, `WOLFSSL_STM32_CUBEMX`, `STM32_HAL_V2` and a timeout),
the HAL modules from Zephyr's `hal_stm32`
(`USE_STM32_HAL_CRYP` and `USE_STM32_HAL_HASH`, see [Kconfig](Kconfig)) and
the clocks of the two peripherals ([src/stm32_hw.c](src/stm32_hw.c)).

## Results

One lap on the board: Zephyr 4.5.1, Mbed TLS 4.1.1 (TF-PSA-Crypto 1.1.1),
wolfPSA 5.9.4 on wolfSSL master (5.9.6), Arm GNU Toolchain 16.2 at `-O2`.
"times faster" is against Mbed TLS. "-" is an algorithm that Mbed TLS in
Zephyr does not have through the PSA Crypto API. As one of the three the
hardware build only runs the lines that have a number in its column.

| Algorithm | Mbed TLS | wolfPSA | times faster | wolfPSA HW | times faster | Unit |
|-----------|---------:|--------:|-------------:|-----------:|-------------:|------|
| RNG | 1.988 | 0.525 | 0.26 |  |  | MiB/s |
| AES-128-CBC encrypt | 2.808 | 3.253 | 1.16 | 7.329 | 2.61 | MiB/s |
| AES-128-CBC decrypt | 2.925 | 3.082 | 1.05 | 7.292 | 2.49 | MiB/s |
| AES-256-CBC encrypt | 2.132 | 2.356 | 1.11 | 7.318 | 3.43 | MiB/s |
| AES-256-CBC decrypt | 2.239 | 2.140 | 0.96 | 7.285 | 3.25 | MiB/s |
| AES-128-GCM encrypt | 1.160 | 1.395 | 1.20 | 3.466 | 2.99 | MiB/s |
| AES-128-GCM decrypt | 1.158 | 1.395 | 1.20 | 3.457 | 2.99 | MiB/s |
| AES-256-GCM encrypt | 1.021 | 1.192 | 1.17 | 3.440 | 3.37 | MiB/s |
| AES-256-GCM decrypt | 1.020 | 1.191 | 1.17 | 3.432 | 3.36 | MiB/s |
| AES-128-CTR | 2.763 | 3.209 | 1.16 |  |  | MiB/s |
| AES-256-CTR | 2.105 | 2.336 | 1.11 |  |  | MiB/s |
| AES-CCM encrypt | 1.131 | 1.003 | 0.89 |  |  | MiB/s |
| AES-CCM decrypt | 1.114 | 1.009 | 0.91 |  |  | MiB/s |
| ChaCha20-Poly1305 encrypt | 4.101 | 3.973 | 0.97 |  |  | MiB/s |
| SHA-256 | 3.058 | 3.431 | 1.12 | 35.653 | 11.66 | MiB/s |
| SHA-384 | 1.711 | 1.540 | 0.90 |  |  | MiB/s |
| SHA-512 | 1.711 | 1.540 | 0.90 |  |  | MiB/s |
| SHA3-256 | 0.527 | 1.569 | 2.98 |  |  | MiB/s |
| SHA3-384 | 0.405 | 1.208 | 2.98 |  |  | MiB/s |
| SHA3-512 | 0.281 | 0.841 | 2.99 |  |  | MiB/s |
| AES-128-CMAC | 2.566 | 2.814 | 1.10 |  |  | MiB/s |
| AES-256-CMAC | 1.989 | 2.114 | 1.06 |  |  | MiB/s |
| HMAC-SHA256 | 3.056 | 3.424 | 1.12 | 35.715 | 11.69 | MiB/s |
| HMAC-SHA384 | 1.710 | 1.539 | 0.90 |  |  | MiB/s |
| HMAC-SHA512 | 1.710 | 1.539 | 0.90 |  |  | MiB/s |
| RSA 2048 sign | 1.392 | 6.081 | 4.37 |  |  | ops/s |
| RSA 2048 verify | 48.479 | 255.652 | 5.27 |  |  | ops/s |
| ECC P-256 key gen | 30.608 | 54.835 | 1.79 |  |  | ops/s |
| ECDSA P-256 sign | 24.140 | 91.091 | 3.77 |  |  | ops/s |
| ECDSA P-256 verify | 7.256 | 105.087 | 14.48 |  |  | ops/s |
| ECDHE P-256 agree | 11.219 | 54.589 | 4.87 |  |  | ops/s |
| ECC P-384 key gen | 15.972 | 15.408 | 0.96 |  |  | ops/s |
| ECDSA P-384 sign | 12.321 | 25.885 | 2.10 |  |  | ops/s |
| ECDSA P-384 verify | 3.516 | 12.748 | 3.63 |  |  | ops/s |
| ECDHE P-384 agree | 5.363 | 9.612 | 1.79 |  |  | ops/s |
| X25519 key gen | 13.488 | 232.150 | 17.21 |  |  | ops/s |
| X25519 agree | 13.493 | 260.386 | 19.30 |  |  | ops/s |
| Ed25519 key gen | - | 222.610 |  |  |  | ops/s |
| Ed25519 sign | - | 289.966 |  |  |  | ops/s |
| Ed25519 verify | - | 228.785 |  |  |  | ops/s |
| ML-KEM-512 key gen | - | 154.753 |  |  |  | ops/s |
| ML-KEM-512 encapsulate | - | 238.943 |  |  |  | ops/s |
| ML-KEM-512 decapsulate | - | 162.057 |  |  |  | ops/s |
| ML-KEM-768 key gen | - | 104.157 |  |  |  | ops/s |
| ML-KEM-768 encapsulate | - | 164.863 |  |  |  | ops/s |
| ML-KEM-768 decapsulate | - | 101.808 |  |  |  | ops/s |
| ML-KEM-1024 key gen | - | 68.771 |  |  |  | ops/s |
| ML-KEM-1024 encapsulate | - | 115.102 |  |  |  | ops/s |
| ML-KEM-1024 decapsulate | - | 66.166 |  |  |  | ops/s |
| ML-DSA-44 key gen | - | 44.477 |  |  |  | ops/s |
| ML-DSA-44 sign | - | 24.343 |  |  |  | ops/s |
| ML-DSA-44 verify | - | 92.576 |  |  |  | ops/s |
| ML-DSA-65 key gen | - | 26.472 |  |  |  | ops/s |
| ML-DSA-65 sign | - | 15.844 |  |  |  | ops/s |
| ML-DSA-65 verify | - | 55.113 |  |  |  | ops/s |
| ML-DSA-87 key gen | - | 15.686 |  |  |  | ops/s |
| ML-DSA-87 sign | - | 11.920 |  |  |  | ops/s |
| ML-DSA-87 verify | - | 32.140 |  |  |  | ops/s |

## How it is compared

The builds have the same compiler and options (`-O2`, Zephyr's
`CONFIG_SPEED_OPTIMIZATIONS`), the same Zephyr and the same board setup:
[prj.conf](prj.conf) is shared. Each provider is set up for speed, and the
first two builds are software alone:

| | Mbed TLS | wolfPSA |
|---|---|---|
| Big number math | `MBEDTLS_HAVE_ASM`, `MBEDTLS_ECP_NIST_OPTIM` | wolfCrypt SP, Cortex-M assembly |
| AES | lookup tables, in RAM | Thumb-2 assembly, lookup tables |
| SHA-2 | C, not the smaller and slower SHA-256 | Thumb-2 assembly |
| SHA-3, ChaCha20, Poly1305, Curve25519 | C | Thumb-2 assembly |
| Random numbers | CTR-DRBG | Hash-DRBG |

What a result is of:

- **Ciphers, hashes and MACs** are one long multipart operation fed 1024
  bytes at a time, so they are the speed of the algorithm.
- **AEADs** (GCM, CCM, ChaCha20-Poly1305) are one single-part call for each
  1024 bytes, as for a TLS record, so they include setting up the key.
- **Key gen** generates a key pair and exports its public key. Mbed TLS
  leaves the work of an ECC public key until it is asked for, so generating
  alone would measure nothing of it.
- **Verify** and ML-KEM **encap** use the public key alone, imported as a
  key of its own, as the other side would. Sign, agree and decap use the
  key pair.
- Each is run for at least a second.
- **Self test.** Before anything is measured each cipher, AEAD, hash and
  MAC is checked against a known answer, so that no result is the speed of
  a wrong one: `Self test: 19 passed, 0 failed` on the UART. The public key
  results check themselves, as every verify, agree and decap has to
  succeed.

Things to know before someone asks:

- **AES.** By default wolfPSA will only build with an AES that is constant
  time, and wolfCrypt has one in C. Mbed TLS's AES uses lookup tables, which
  is not. To compare like with like the wolfPSA build has
  `CONFIG_WOLFPSA_AES_FAST=y`, which allows wolfCrypt's table based Thumb-2
  AES. Take the option out of [wolfpsa.conf](wolfpsa.conf), and
  `GCM_TABLE_4BIT` and the `WOLFSSL_ARMASM*` AES out of
  [src/user_settings.h](src/user_settings.h), for the hardened one.
- **RNG.** wolfPSA makes a new DRBG from fresh entropy for each call of
  `psa_generate_random()`, where Mbed TLS keeps one. That is why Mbed TLS is
  faster at the RNG line, and it is a cost in every wolfPSA signature and
  key generation too.
- **Key pairs.** wolfPSA keeps the private key of a key pair and works the
  public key out again each time it is needed. So key gen, which exports
  the public key, is two scalar multiplications, and that is why P-384 key
  gen is no faster than Mbed TLS. ML-KEM keeps its seed in the same way.
- **SHA-384/512 and AES-CCM** are about a tenth slower with wolfPSA. The
  unrolled SHA-512 assembly is larger than the 8 KB instruction cache of the
  STM32U5.
- **Size.** The Mbed TLS build is 124 KB of flash and the wolfPSA build is
  434 KB. They are not the same thing: the wolfPSA build has Ed25519, ML-KEM
  and ML-DSA as well, and is built for speed with unrolled assembly. This
  demo does not compare sizes.

## Hardware crypto

The third build, `wolfpsa-hw`, is the wolfPSA build with wolfCrypt's STM32
port: AES-ECB, CBC and GCM on the AES peripheral and SHA-256 on the HASH
peripheral, through the STM32Cube HAL that Zephyr already has. The rest is
the same code as the wolfPSA build. The random numbers stay with Zephyr's
entropy driver, and the PKA is left off: wolfCrypt's SP assembly is faster
than the PKA for P-256 on this MCU, see the
[wolfCrypt-bench](../wolfCrypt-bench) example.

As one of the builds that take turns it only runs AES-CBC, AES-GCM, SHA-256
and HMAC-SHA256, which is what the hardware is faster at.
`make flash-wolfpsa-hw` is the build alone, with every line. Alone, against
wolfPSA in software:

| | wolfPSA | wolfPSA HW | |
|---|---:|---:|---|
| AES-128-CBC | 3.25 | 7.33 | MiB/s |
| AES-256-CBC | 2.36 | 7.32 | MiB/s |
| AES-128-GCM | 1.40 | 3.47 | MiB/s |
| AES-256-GCM | 1.19 | 3.44 | MiB/s |
| SHA-256, HMAC-SHA256 | 3.43 | 35.7 | MiB/s |
| RNG | 0.53 | 0.84 | MiB/s |
| AES-128-CTR | 3.21 | 2.07 | MiB/s |
| AES-CCM | 1.00 | 0.81 | MiB/s |
| AES-128-CMAC | 2.81 | 2.06 | MiB/s |

The last three are slower with the hardware: wolfCrypt's STM32 port does
them one AES block at a time through the HAL. The RNG is faster because its
DRBG is SHA-256. The public key results are within a few percent.

**Mbed TLS can use this hardware too**, and somebody may ask. Zephyr's
`hal_stm32` has PSA Crypto drivers for the STM32 AES and HASH, marked
experimental, that Mbed TLS calls. They are not one of the builds here, but
this is what they do on this board, from the same benchmark:

| | Mbed TLS with the STM32 drivers | wolfPSA HW | |
|---|---:|---:|---|
| AES-128-CBC | 7.52 | 7.33 | MiB/s |
| AES-128-GCM | 4.90 | 3.47 | MiB/s |
| AES-128-CTR | 7.52 | 2.07 | MiB/s |
| AES-CCM | 3.99 | 0.81 | MiB/s |
| AES-128-CMAC | 2.57 | 2.06 | MiB/s |
| SHA-256 | 38.3 | 35.7 | MiB/s |

So with the hardware on both sides the two are level for CBC and SHA-256,
and Mbed TLS is ahead for GCM, CTR and CCM, where its driver gives the
peripheral the whole 1024 bytes in the mode itself. The hardware build
shows that wolfCrypt's hardware ports come with wolfPSA. It is not a result
against Mbed TLS: the software columns and the public key results are.

One thing about those drivers: in Zephyr 4.5.1 the AES-GCM and AES-CCM
driver stops on an assert unless the additional data is a multiple of 4
bytes long. It is 13 bytes in this benchmark, as for a TLS 1.2 record, so
the numbers above are with 16. To run it, from the workspace:

```
west build -b wolfdemo -d build/mbedtls-hw /path/to/wolfPSA-zephyr -- \
    -DPROVIDER=mbedtls -DCONFIG_USE_STM32_HAL_PSA_CRYPTO_DRIVERS=y \
    -DEXTRA_CFLAGS=-DAEAD_AAD_SIZE=16u
```

## Other builds

```
make wolfpsa          # wolfPSA alone, it runs the benchmark again and again
make wolfpsa-hw       # wolfPSA with the STM32 hardware alone
make mbedtls          # Mbed TLS alone
make flash-wolfpsa    # build and flash one of them
make flash-wolfpsa-hw
make flash-mbedtls
make clean
make WEST_ARGS="-p always"                # build from nothing
make MULTI="mbedtls wolfpsa" flash        # only these take turns
```

`MULTI` is the builds of `make` and `make flash`, in the order they run. They
share the flash equally.

The Makefile only wraps `west build`, and prints each command. A build by
hand, in the workspace:

```
. .venv/bin/activate
export ZEPHYR_TOOLCHAIN_VARIANT=gnuarmemb GNUARMEMB_TOOLCHAIN_PATH=/usr
west build -b wolfdemo -d build/wolfpsa /path/to/wolfPSA-zephyr -- -DPROVIDER=wolfpsa
```

`GNUARMEMB_TOOLCHAIN_PATH` is where the toolchain is, without the `bin`:
`/opt/homebrew` for the one from Homebrew.

`make` uses the `arm-none-eabi-gcc` on the `PATH`. To use the Zephyr SDK
instead, set `ZEPHYR_TOOLCHAIN_VARIANT=zephyr` in the environment.

[west.yml](west.yml) pins Zephyr to v4.5.1 and wolfSSL and wolfPSA to the
commits of their master branches that this was last run with. wolfPSA needs
a wolfSSL newer than 5.9.4. After changing it run `make setup` again.

## On the board

- **USB-C** is the UART, 115200 8N1, through the CH340.
- **LED bars**: each result makes the wolf bark, a fade from the smallest
  bar to the largest. The benchmark is not timing anything while it barks.
- **BT2** held during reset: the LED fade demo, with no benchmark.
- **Reset** starts the build that was running again. After power on the
  first build, Mbed TLS, runs first.

## UART output

```
wolfSSL STM32U585 @ 160 MHz, PSA Crypto on Zephyr 4.5.1
wolfPSA 5.9.4 (wolfSSL 5.9.6), benchmark run 7
Build 2 of 3: Mbed TLS, wolfPSA, wolfPSA HW
Self test: 19 passed, 0 failed
RNG                        536 KiB took 1.002 seconds,  535.174 KiB/s
AES-128-CBC-enc              3 MiB took 1.000 seconds,    3.241 MiB/s
...
RSA     2048     sign         7 ops took 1.151 sec, avg 164.427 ms, 6.082 ops/sec
RSA     2048   verify       256 ops took 1.001 sec, avg 3.912 ms, 255.618 ops/sec
ECC   [      SECP256R1]   256  key gen        55 ops took 1.003 sec, avg 18.243 ms, 54.815 ops/sec
...
Benchmark complete
```

The result lines are in the format of the wolfCrypt benchmark. An algorithm
that the provider does not have gets a line like
`ML-KEM 768               not available from Mbed TLS`.

## How the builds take turns

An image can only have one PSA Crypto provider, as both define the `psa_*()`
functions. So there are three images of the application in the flash, each
linked for its own third of it (680 KB): Mbed TLS at 0x08000000, wolfPSA at
0x080AA000 and wolfPSA with the hardware at 0x08154000. `make` builds them
and joins them into one hex file. [CMakeLists.txt](CMakeLists.txt) works out
the places from `MULTI`.

A build runs the benchmark once, notes which build is next and resets the
MCU, so each starts from the same state. The first build is the one that
starts after a reset. Before it does anything else
(`soc_reset_hook()` in [src/builds.c](src/builds.c)) it looks at the note
and, if it is another build's turn, jumps to its reset handler. The note
is in the last 4 KB of the SRAM, which [app.overlay](app.overlay) keeps from
Zephyr. A reset does not clear it and power on does.

## Files

```
wolfPSA-zephyr/
|-- Makefile                 # setup, build and flash: wraps west
|-- west.yml                 # the Zephyr workspace: Zephyr, wolfSSL, wolfPSA
|-- CMakeLists.txt           # the application, -DPROVIDER=mbedtls|wolfpsa|wolfpsa-hw
|-- Kconfig                  # the options of the builds
|-- prj.conf                 # what the builds share
|-- mbedtls.conf             # PSA Crypto from Mbed TLS
|-- wolfpsa.conf             # PSA Crypto from wolfPSA
|-- wolfpsa-hw.conf          # ... and the STM32 AES and HASH
|-- app.overlay              # the RAM that is kept over a reset
|-- boards/wolfssl/wolfdemo/ # the wolfDemo board for Zephyr
`-- src/
    |-- psa_bench.c          # the benchmark: PSA Crypto API only
    |-- main.c               # banner, timer, run loop
    |-- provider_mbedtls.c   # name and version of the provider
    |-- provider_wolfpsa.c
    |-- user_settings.h      # wolfCrypt configuration for wolfPSA
    |-- stm32_hw.c           # the clocks of the AES and HASH
    |-- builds.c             # the builds taking turns
    |-- leds.c               # the bark
    `-- rsa_key.h            # RSA 2048 test key
```

The board definition in `boards/` can be used for any Zephyr application on
the wolfDemo board: add this directory to `BOARD_ROOT` and build with
`-b wolfdemo`.
