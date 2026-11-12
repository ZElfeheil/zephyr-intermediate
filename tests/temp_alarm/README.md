# Temperature alarm tests

Run all commands from the repository root, the directory that contains `app/`
and `tests/`. Activate the Python environment that provides `west` first. For
the local macOS setup used by this project:

```sh
source ../zephyr-intermediate/.venv/bin/activate
```

## Run the tests

### Linux

`native_sim` runs both the shuffled and ordered test configurations:

```sh
west twister -T tests/temp_alarm -p native_sim -vv
```

### macOS

`native_sim` is Linux-only. Run the tests with QEMU instead:

```sh
west twister -T tests/temp_alarm \
  -p qemu_cortex_m3 \
  --force-platform \
  -vv
```

`--force-platform` overrides the test configuration's `native_sim` platform
allow-list. A complete Task 2 run executes 13 tests in each configuration, for
26 passing test cases in total.

## Generate the coverage report

### Linux

Use the host `gcov` because `native_sim` is compiled with the host GCC:

```sh
west twister -T tests/temp_alarm -p native_sim \
  --coverage \
  --coverage-tool gcovr \
  --gcov-tool gcov \
  --coverage-basedir app/modules/temp_alarm \
  -O twister-out-coverage
```

### macOS

Use the QEMU MPS2 Cortex-M33 target, which supports Zephyr coverage, and use
the `gcov` binary from the same Arm Zephyr toolchain that compiled the test:

```sh
export ZEPHYR_SDK_INSTALL_DIR=/Users/zeyadelfeheil/zephyr-sdk-1.0.0

west twister -T tests/temp_alarm \
  -s homework.unit.temp_alarm.ordered \
  -p mps2/an521/cpu0 \
  --force-platform \
  --coverage \
  --coverage-tool gcovr \
  --gcov-tool "$ZEPHYR_SDK_INSTALL_DIR/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-gcov" \
  --coverage-basedir app/modules/temp_alarm \
  -O twister-out
```

Change `ZEPHYR_SDK_INSTALL_DIR` if the SDK is installed elsewhere.

Select the ordered scenario for the macOS coverage run. Running both scenarios
with coverage on MPS2 can exhaust the test runner's stack in the shuffled
configuration. One complete configuration covers the same production code.

Open the HTML report on macOS:

```sh
open twister-out/coverage/index.html
```

On Linux, use:

```sh
xdg-open twister-out-coverage/coverage/index.html
```

At `l8-task2`, the expected coverage for `temp_alarm.c` is:

```text
Lines:     100.0% (54/54)
Functions: 100.0% (5/5)
Branches:  100.0% (18/18)
```

If `west` reports that `gcovr` is missing, install it in the active virtual
environment:

```sh
python -m pip install gcovr
```
