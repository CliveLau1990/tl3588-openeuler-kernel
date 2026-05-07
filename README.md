NOTE. 已验证以下驱动模块测试用例：
- [√] Ethernet - 八、各测试套件用法 -> 4. Ethernet
- [√] Timer    - 八、各测试套件用法 -> 5. Timer
- [√] RTC      - 八、各测试套件用法 -> 6. RTC


# TL3588 driver-tests 使用说明

本文说明 TL3588 initramfs 驱动测试套件的组成、构建方式、板端运行命令、配置变量、主机端配合工具以及各类用例的硬件前提。相关文件如下：

- `initramfs/etc/driver-tests.conf`：板端默认配置，所有参数都可以用环境变量覆盖。
- `initramfs/usr/bin/driver-tests`：板端 Shell 测试入口，负责设备探测、用例选择、结果汇总。
- `tools/tl3588-driver-tests/`：Native C helper 源码和主机端 Ethernet peer 工具。

## 一、整体架构

测试套件分为三层：

1. `driver-tests` Shell runner

   运行在 TL3588 initramfs 中，路径是 `/usr/bin/driver-tests`。它负责读取 `/etc/driver-tests.conf`，选择测试套件或单个 case，调用 `/usr/bin/driver-test-helper`，并输出统一的状态和汇总。

2. `driver-test-helper` Native helper

   运行在板端，路径是 `/usr/bin/driver-test-helper`。源码位于 `tools/tl3588-driver-tests/`。它负责 BusyBox shell 不适合直接完成的底层接口，例如 termios、sysfs GPIO poll、SocketCAN、AF_PACKET、timerfd、RTC ioctl、spidev ioctl、PCI sysfs 扫描等。

3. 主机端 peer

   当前只有 Ethernet 需要仓库内置主机端配合脚本：`tools/tl3588-driver-tests/host/ethernet-peer.py`。它在 PC 上提供 TCP HTTP 服务、UDP echo 服务，并可在 Linux 上提供 raw Ethernet echo。

initramfs 文件清单 `initramfs.list` 已包含以下板端文件：

```text
/etc/driver-tests.conf
/usr/bin/driver-tests
/usr/bin/driver-test-helper
```

## 二、源码目录职责

`tools/tl3588-driver-tests/` 不是板端直接执行的目录，而是 helper 源码和主机辅助脚本目录。核心文件职责如下：

| 文件 | 职责 |
| --- | --- |
| `Makefile` | 交叉编译 `driver-test-helper`，默认输出到 `initramfs/usr/bin/driver-test-helper`，使用静态链接。 |
| `driver-test-helper.c` | helper 命令分发入口，把 `uart`、`gpio-edge`、`can-rw` 等子命令派发到各模块。 |
| `helper-common.h` | 统一声明 helper 子命令、退出码和公共工具函数。 |
| `common.c` | 提供统一输出、数值解析、路径检查、单调时间和 sysfs 写文件等通用函数。 |
| `netdev.c` | 提供网络接口 index 查询和 up/down 设置，供 CAN 和 Ethernet 共用。 |
| `uart.c` | 使用 termios 配置串口并执行发送/接收检查。 |
| `gpio.c` | 使用 legacy sysfs GPIO export/direction/value/edge 和 poll 完成 GPIO 测试。 |
| `can.c` | 使用 rtnetlink 配置 CAN bitrate，并用 SocketCAN RAW socket 收发帧。 |
| `ethernet.c` | 使用 TCP/UDP socket 和 Linux AF_PACKET raw socket 完成以太网测试。 |
| `timer.c` | 使用 `timerfd_create(CLOCK_MONOTONIC)` 验证周期和单次定时。 |
| `rtc.c` | 使用 `RTC_SET_TIME`、`RTC_RD_TIME` ioctl 验证 RTC 设置、读取和非法值拒绝。 |
| `spi.c` | 使用 spidev ioctl 配置 mode/speed/bits，并做 loopback 数据一致性检查。 |
| `pcie.c` | 扫描 `/sys/bus/pci/devices` 并检查设备数量和 BAR resource。 |
| `host/ethernet-peer.py` | PC 端 Ethernet peer，提供 TCP HTTP、UDP echo，以及 Linux raw Ethernet echo。 |

Shell runner 和 helper 的边界很明确：`driver-tests` 决定“跑哪些用例、怎么解释配置、如何汇总”；helper 只负责“执行一个底层动作并返回退出码”。因此新增用例时通常需要同时考虑两处：Shell 中新增 case 映射和默认配置，C helper 中新增底层子命令或复用已有子命令。

## 三、构建与部署

### 1. 构建 helper

在仓库根目录执行：

```bash
source ./setenv
make -C tools/tl3588-driver-tests
```

`tools/tl3588-driver-tests/Makefile` 默认使用 `$(CROSS_COMPILE)gcc` 静态链接生成：

```text
initramfs/usr/bin/driver-test-helper
```

如果需要清理后重建：

```bash
source ./setenv
make -C tools/tl3588-driver-tests clean
make -C tools/tl3588-driver-tests
```

### 2. 构建 initramfs/启动镜像

常规流程：

```bash
source ./setenv
make TL3588-linux_defconfig
make olddefconfig
make tl3588-evm.img -j"$(nproc)"
```

如果只修改了 `initramfs/usr/bin/driver-tests` 或 `initramfs/etc/driver-tests.conf`，仍需重新生成包含 initramfs 的启动镜像后再烧录或启动。

### 3. 板端启动后确认入口

进入 initramfs shell 后，先执行：

```sh
driver-tests detect
driver-tests list
```

`detect` 用于列出当前板端可见的网络接口、串口、GPIO chip、RTC、I2C、SPI 设备。`list` 用于列出脚本支持的 case ID、原始测试模块名和中文说明。

## 四、板端基本命令

```sh
driver-tests detect
driver-tests list
driver-tests run all
driver-tests run uart
driver-tests run gpio
driver-tests run can
driver-tests run ethernet
driver-tests run timer
driver-tests run rtc
driver-tests run spi
driver-tests run pcie
driver-tests run <CASE_ID>
```

示例：

```sh
driver-tests run timer
driver-tests run timer_oneshot
DT_UART_DEV=/dev/ttyS3 driver-tests run uart_baud_rates
DT_GPIO_IN=120 DT_GPIO_OUT=121 driver-tests run gpio_both_edges
```

`run all` 会按以下顺序执行：

```text
uart -> gpio -> can -> ethernet -> timer -> rtc -> spi -> pcie
```

注意：一个 case ID 可能展开成多条实际检查。例如 `uart_parity` 会测试 none/even/odd 多种配置，输出中可能出现 `uart_parity`、`uart_parity_even`、`uart_parity_odd` 等内部状态行。

## 五、结果状态与退出码

板端输出格式：

```text
[PASS] case_id - 描述
  helper 输出
[NEEDS_HW] case_id - 描述
== summary ==
PASS=1 FAIL=0 SKIP=0 NEEDS_HW=1
```

状态含义：

| 状态 | 含义 |
| --- | --- |
| `PASS` | 自动检查通过。 |
| `FAIL` | 自动检查明确失败，通常表示驱动行为不符合预期、参数非法或系统调用返回异常。 |
| `SKIP` | 当前系统缺少对应接口或默认配置未启用该项，例如没有 `/dev/spidev*`。 |
| `NEEDS_HW` | 需要外部硬件、peer、接线、信号源或人工确认；也可能表示已完成发送/配置但未收到对端响应。 |

`driver-tests run ...` 的最终退出状态由 summary 决定：只要 `FAIL=0`，即使存在 `SKIP` 或 `NEEDS_HW`，命令也会返回成功。这适合早期 bring-up，避免没有接线的硬件项阻塞整套 smoke test。做正式验收时应人工检查 `SKIP` 和 `NEEDS_HW` 是否符合预期。

## 六、配置机制

`driver-tests` 启动时会读取：

```sh
CONFIG=${DRIVER_TEST_CONFIG:-/etc/driver-tests.conf}
[ -f "$CONFIG" ] && . "$CONFIG"
```

因此有两种覆盖方式：

1. 临时环境变量覆盖：

   ```sh
   DT_UART_DEV=/dev/ttyS3 driver-tests run uart
   DT_ENABLE_LONG_TESTS=1 driver-tests run timer_long
   ```

2. 指定另一份配置文件：

   ```sh
   DRIVER_TEST_CONFIG=/tmp/driver-tests-board-a.conf driver-tests run all
   ```

配置文件是 shell 脚本片段，必须保持 POSIX shell 兼容。默认文件用 `: "${VAR:=default}"` 设置默认值，所以外部环境变量优先级更高。

## 七、配置变量参考

### 通用

| 变量 | 默认值 | 说明 |
| --- | --- | --- |
| `DT_HELPER` | `/usr/bin/driver-test-helper` | 板端 native helper 路径。 |
| `DRIVER_TEST_CONFIG` | `/etc/driver-tests.conf` | Shell runner 读取的配置文件路径。 |

### UART

| 变量 | 默认值 | 说明 |
| --- | --- | --- |
| `DT_UART_DEV` | `/dev/ttyS0` | 被测串口设备。 |
| `DT_UART_TIMEOUT_MS` | `1000` | 每轮等待对端数据的超时时间。 |
| `DT_UART_LOOPS` | `10` | 发送/接收循环次数。 |
| `DT_UART_PAYLOAD` | `tl3588-uart-test` | 发送 payload。 |

UART helper 支持的波特率包括 `9600`、`19200`、`38400`、`57600`、`115200`、`230400`、`460800`、`500000`、`921600`、`1000000`、`1500000`、`2000000`、`3000000`。

### GPIO

| 变量 | 默认值 | 说明 |
| --- | --- | --- |
| `DT_GPIO_IN` | 空 | 边沿中断输入 GPIO 编号。 |
| `DT_GPIO_OUT` | 空 | 边沿测试输出 GPIO 编号。 |
| `DT_GPIO_TOGGLE` | 空 | 单独做 open/close 或电平切换的 GPIO；为空时使用 `DT_GPIO_OUT`。 |
| `DT_GPIO_TRANSITIONS` | `4` | 边沿测试输出翻转次数。 |
| `DT_GPIO_DELAY_US` | `20000` | 每次翻转后的等待时间，单位微秒。 |

边沿测试要求 `DT_GPIO_OUT` 物理短接到 `DT_GPIO_IN`。GPIO 编号是 Linux 全局 GPIO 编号，不是 DTS 中的 bank/pin 文本名。

### CAN

| 变量 | 默认值 | 说明 |
| --- | --- | --- |
| `DT_CAN0` | `can0` | 主 CAN 接口。 |
| `DT_CAN1` | `can1` | 第二 CAN 接口，用于 `can_multi`。 |
| `DT_CAN_LOOPS` | `100` | CAN 收发循环次数。 |
| `DT_CAN_TIMEOUT_MS` | `50` | 每轮等待 CAN 帧的超时时间。 |

CAN helper 会通过 rtnetlink 配置 bitrate，关闭接口、设置 bitrate、再拉起接口，然后使用 SocketCAN RAW socket 收发标准帧、扩展帧或 RTR 帧。

### Ethernet

| 变量 | 默认值 | 说明 |
| --- | --- | --- |
| `DT_ETH_IFACE` | `eth0` | 被测以太网接口。TCP/UDP helper 会通过 `SO_BINDTODEVICE` 绑定到该接口。 |
| `DT_ETH_ADDR` | 按接口自动设定 | 板端 IPv4 地址。未由环境变量指定时，`eth0/eth1/eth2` 分别默认设为 `192.168.1.220/221/222`。 |
| `DT_ETH_NETMASK` | `255.255.255.0` | 板端网络掩码。 |
| `DT_TCP_HOST` | `192.168.1.233` | 主机端 TCP HTTP peer 地址。 |
| `DT_TCP_PORT` | `8080` | 主机端 TCP HTTP 端口。 |
| `DT_TCP_PATH` | `/` | HTTP GET 路径。 |
| `DT_UDP_HOST` | `192.168.1.233` | 主机端 UDP echo peer 地址。 |
| `DT_UDP_PORT` | `10007` | 主机端 UDP echo 端口。 |
| `DT_ETH_DST_MAC` | 空 | raw Ethernet 目标 MAC；为空时板端 `eth_raw` 默认跳过。 |
| `DT_ETH_ETHERTYPE` | `0x88b5` | raw Ethernet ethertype。 |
| `DT_ETH_RAW_LOOPS` | `1` | raw Ethernet echo 轮数。 |
| `DT_NET_TIMEOUT_MS` | `3000` | TCP/UDP/raw 等待超时时间。 |

`prepare_net_iface` 会在测试前执行 `ifconfig lo up`，并根据 `DT_ETH_ADDR` 配置 `DT_ETH_IFACE`。如果显式设置 `DT_ETH_ADDR=` 为空，脚本只会拉起接口，不配置 IPv4 地址。

### Timer

| 变量 | 默认值 | 说明 |
| --- | --- | --- |
| `DT_TIMER_TOLERANCE_PCT` | `30` | 常规 timer 允许误差百分比。 |
| `DT_TIMER_SHORT_TOLERANCE_PCT` | `300` | 10us/100us 等短周期用例允许误差百分比。 |
| `DT_ENABLE_LONG_TESTS` | `0` | 是否启用长时间测试。 |
| `DT_TIMER_LONG_SECONDS` | `3600` | 长时间 timer/CAN 测试时长基准。 |

长时间用例默认不运行，返回 `NEEDS_HW`。需要时显式设置：

```sh
DT_ENABLE_LONG_TESTS=1 DT_TIMER_LONG_SECONDS=3600 driver-tests run timer_long
```

### RTC

| 变量 | 默认值 | 说明 |
| --- | --- | --- |
| `DT_RTC_DEV` | `/dev/rtc0` | 被测 RTC 设备。 |
| `DT_RTC_YEAR` | `2024` | 设置的年份。 |
| `DT_RTC_MON` | `11` | 设置的月份，范围 1-12。 |
| `DT_RTC_MDAY` | `1` | 设置的日。 |
| `DT_RTC_HOUR` | `12` | 设置的小时。 |
| `DT_RTC_MIN` | `0` | 设置的分钟。 |
| `DT_RTC_SEC` | `0` | 设置的秒。 |
| `DT_RTC_SLEEP_S` | `10` | 设置后等待再读取的秒数。 |

RTC helper 使用 `RTC_SET_TIME` 和 `RTC_RD_TIME`，按 UTC 风格数值直接传给内核 RTC ioctl，不做时区转换。

### SPI

| 变量 | 默认值 | 说明 |
| --- | --- | --- |
| `DT_SPI_DEV` | 空 | spidev 设备，例如 `/dev/spidev0.0`。当前基础 DTS 未暴露 spidev，默认跳过。 |
| `DT_SPI_LOOPS` | `100` | SPI loopback 轮数。 |
| `DT_SPI_LEN` | `16` | 每次传输长度。 |
| `DT_SPI_SPEED_LOW` | `5000000` | 低速测试频率。 |
| `DT_SPI_SPEED_MID` | `10000000` | 中速测试频率。 |
| `DT_SPI_SPEED_HIGH` | `50000000` | 高速测试频率。 |

SPI 测试要求 MOSI/MISO loopback，或者外部 SPI 从设备能原样回显数据。否则可能 `NEEDS_HW` 或 `FAIL`。

### PCIe

| 变量 | 默认值 | 说明 |
| --- | --- | --- |
| `DT_PCIE_MIN_DEVICES` | `1` | `/sys/bus/pci/devices` 中期望至少枚举到的 PCIe 设备数量。 |

PCIe helper 会统计 PCI 设备数量，并检查 `resource` 中是否存在有效 BAR。

## 八、各测试套件用法

### 1. UART

列出的 case：

```text
uart_stop_bits
uart_parity
uart_invalid_mode
uart_multitask
uart_baud_rates
```

典型命令：

```sh
DT_UART_DEV=/dev/ttyS3 driver-tests run uart
DT_UART_DEV=/dev/ttyS3 DT_UART_LOOPS=100 driver-tests run uart_baud_rates
```

硬件要求：

- 需要串口对端把数据回送给 TL3588，才能得到强校验 `PASS`。
- 如果串口能打开、能配置、能发送，但没有收到对端数据，结果为 `NEEDS_HW`。
- `uart_invalid_mode` 对应 RTOS 风格的 RX poll/TX interrupt 模式选择，Linux tty 无对应通用 userspace 接口，脚本会返回 `SKIP`。

排查建议：

- 先用 `driver-tests detect` 确认 `/dev/ttyS*`。
- 确认被测串口没有被控制台或其他进程占用。
- 确认对端波特率、停止位、校验位跟当前 case 匹配。

### 2. GPIO

列出的 case：

```text
gpio_both_edges
gpio_open_close
gpio_periodic_irq
gpio_falling_edge
gpio_rising_edge
gpio_low_level_irq
gpio_high_level_irq
gpio_level_voltage
```

边沿测试示例：

```sh
DT_GPIO_IN=120 DT_GPIO_OUT=121 driver-tests run gpio_both_edges
DT_GPIO_IN=120 DT_GPIO_OUT=121 driver-tests run gpio_rising_edge
DT_GPIO_IN=120 DT_GPIO_OUT=121 driver-tests run gpio_falling_edge
```

打开关闭/电平切换示例：

```sh
DT_GPIO_TOGGLE=121 driver-tests run gpio_open_close
DT_GPIO_TOGGLE=121 driver-tests run gpio_level_voltage
```

硬件要求：

- `gpio_both_edges`、`gpio_rising_edge`、`gpio_falling_edge` 要求 `DT_GPIO_OUT` 短接到 `DT_GPIO_IN`。
- `gpio_level_voltage` 会切换 GPIO 输出，但脚本无法测量引脚电压，仍会额外输出一条 `gpio_level_voltage_manual NEEDS_HW`，提示需要万用表或示波器确认 3.3V/0V。
- `gpio_periodic_irq`、`gpio_low_level_irq`、`gpio_high_level_irq` 需要板级信号源或专用内核测试驱动，通用 sysfs GPIO userspace 无法严格证明，默认 `NEEDS_HW`。

排查建议：

- Linux 全局 GPIO 编号需要根据当前内核 gpiochip base 计算。
- 如果 export 失败，检查 GPIO 是否已被其他驱动占用或 pinmux 是否配置为 GPIO。
- 边沿测试无事件时，优先检查短接、方向、上下拉和电平范围。

### 3. CAN

列出的 case：

```text
can_rtr_500k
can_rtr_250k
can_rtr_125k
can_rtr_100k
can_rtr_50k
can_rtr_10k
can_multi
can_long
can_nonblock_read
can_timeout_zero
can_timeout
can_reboot
can_rw
can_open_close
can_clear_ext_filter
can_rate_50k
```

典型命令：

```sh
DT_CAN0=can0 driver-tests run can_rw
DT_CAN0=can0 DT_CAN1=can1 driver-tests run can_multi
DT_CAN0=can0 DT_CAN_LOOPS=1000 driver-tests run can_rate_50k
```

硬件要求：

- 需要 CAN transceiver、总线终端电阻和可响应或可回环的对端。
- helper 会打开 CAN RAW loopback 和 receive-own-message，但实际控制器、驱动和总线状态仍会影响是否能观察到 RX。
- `can_multi` 会分别测试 `DT_CAN0` 和 `DT_CAN1`。
- `can_long` 默认不运行，需要 `DT_ENABLE_LONG_TESTS=1`。
- `can_reboot` 需要外部控制器在反复重启板端时监测通信，脚本默认 `NEEDS_HW`。

排查建议：

- `SKIP: CAN interface can0 not found` 表示接口名不匹配或驱动未注册 netdev。
- `NEEDS_HW: cannot configure bitrate` 常见原因是接口不支持该速率、设备忙、无权限或底层驱动状态异常。
- `transmitted, no CAN frame received` 通常检查收发器供电、H/L 接线、终端电阻、对端速率和总线错误计数。

### 4. Ethernet

列出的 case：

```text
eth_tcp_http
eth_udp
eth_raw
```

#### 主机端 TCP/UDP 验证

在 PC 上配置网卡，例如 Linux：

```bash
sudo ip addr add 192.168.1.233/24 dev <host-nic>
sudo ip link set <host-nic> up
python3 tools/tl3588-driver-tests/host/ethernet-peer.py --host-ip 192.168.1.233
```

Windows 也可运行同一 Python 脚本做 TCP/UDP 验证；raw Ethernet 会显示 unsupported 或 disabled。

脚本启动后会打印一条板端命令，例如：

```sh
DT_TCP_HOST=192.168.1.233 DT_TCP_PORT=8080 DT_UDP_HOST=192.168.1.233 DT_UDP_PORT=10007 DT_NET_TIMEOUT_MS=3000 driver-tests run ethernet
```

在 TL3588 上执行脚本打印的命令即可。

![Host ethernet-peer.py](.assets/host_ethernet-peer.png)

#### Linux raw Ethernet 验证

raw Ethernet 需要 Linux 主机、root 权限或 `CAP_NET_RAW`，并指定主机网卡：

```bash
sudo python3 tools/tl3588-driver-tests/host/ethernet-peer.py \
  --host-ip 192.168.1.233 \
  --iface <host-nic> \
  --raw-loops 10
```

启用 raw 后，主机脚本会把 `DT_ETH_DST_MAC=<host-mac>`、`DT_ETH_ETHERTYPE=0x88b5`、`DT_ETH_RAW_LOOPS=<n>` 打印到板端命令中。板端 `eth_raw` 会发送固定 magic payload，等待主机 echo，并输出 `latency_us min/avg/max`。

#### 板端手动示例

```sh
DT_ETH_IFACE=eth0 \
DT_ETH_ADDR=192.168.1.220 \
DT_TCP_HOST=192.168.1.233 \
DT_TCP_PORT=8080 \
DT_UDP_HOST=192.168.1.233 \
DT_UDP_PORT=10007 \
driver-tests run ethernet
```

只测 TCP：

```sh
DT_ETH_IFACE=eth0 DT_TCP_HOST=192.168.1.233 driver-tests run eth_tcp_http
```

只测 UDP：

```sh
DT_ETH_IFACE=eth0 DT_UDP_HOST=192.168.1.233 driver-tests run eth_udp
```

只测 raw：

```sh
DT_ETH_IFACE=eth0 DT_ETH_DST_MAC=aa:bb:cc:dd:ee:ff driver-tests run eth_raw
```

![TL3588 ETH0](.assets/tl3588_ethernet-eth0.png)

![TL3588 ETH1](.assets/tl3588_ethernet-eth1.png)

![TL3588 ETH2](.assets/tl3588_ethernet-eth2.png)

排查建议：

- 先确认链路：`driver-tests detect` 查看 `ethX state` 和 MAC。
- TCP/UDP 的 `HOST` 必须是 IPv4 字面量；initramfs helper 不做 DNS 解析。
- `eth_raw` 默认跳过，因为主机 MAC 是硬件相关的；只有设置 `DT_ETH_DST_MAC` 才运行。
- 如果有多网口，务必设置 `DT_ETH_IFACE`，helper 会绑定到该接口，避免路由选错。

### 5. Timer

列出的 case：

```text
timer_long
timer_mixed
timer_duration
timer_periodic
timer_oneshot
```

典型命令：

```sh
driver-tests run timer
driver-tests run timer_duration
DT_TIMER_TOLERANCE_PCT=50 driver-tests run timer_periodic
DT_ENABLE_LONG_TESTS=1 DT_TIMER_LONG_SECONDS=3600 driver-tests run timer_long
```

测试内容：

- 使用 `timerfd_create(CLOCK_MONOTONIC)`。
- `timer_duration` 覆盖 10us、100us、1ms、1s。
- `timer_mixed` 覆盖 100us 周期、1ms 周期、1s oneshot。
- `timer_periodic` 检查 1ms 周期计数。
- `timer_oneshot` 检查 100ms 单次定时。

![TL3588 Timer](.assets/tl3588_timer.png)

排查建议：

- 早期 bring-up 环境负载、调度延迟、串口打印都可能影响短周期 timer，必要时调整 `DT_TIMER_SHORT_TOLERANCE_PCT`。
- 长时间测试默认关闭，避免一次 `run all` 卡住一小时。

### 6. RTC

列出的 case：

```text
rtc_power_cycle
rtc_invalid
rtc_set
```

典型命令：

```sh
DT_RTC_DEV=/dev/rtc0 driver-tests run rtc
DT_RTC_DEV=/dev/rtc0 DT_RTC_YEAR=2026 DT_RTC_MON=5 DT_RTC_MDAY=6 driver-tests run rtc_set
```

测试内容：

- `rtc_set` 设置 RTC 时间，sleep 指定秒数后读取，检查时间增量是否合理。
- `rtc_invalid` 尝试设置非法 RTC 时间，期望驱动拒绝。
- `rtc_power_cycle` 需要断电保持验证，脚本默认 `NEEDS_HW`。

断电保持建议流程：

1. 执行 `driver-tests run rtc_set`，确认 `PASS`。
2. 断开主电源，保持 RTC 后备电源。
3. 等待一段时间后重新上电进入 initramfs。
4. 手动读取 `/dev/rtc0` 或扩展脚本验证时间是否继续递增。

![TL3588 RTC](.assets/tl3588_rtc.png)

### 7. SPI

列出的 case：

```text
spi_bitrate
spi_loopback
```

典型命令：

```sh
DT_SPI_DEV=/dev/spidev0.0 driver-tests run spi
DT_SPI_DEV=/dev/spidev0.0 DT_SPI_LOOPS=1000 DT_SPI_LEN=32 driver-tests run spi_loopback
```

硬件要求：

- 当前基础 `tl3588-evm.dts` 未暴露 spidev，默认 `DT_SPI_DEV` 为空，因此 `spi_bitrate` 和 `spi_loopback` 会 `SKIP`。
- 启用 spidev 后，需要 MOSI/MISO loopback 或能回显的 SPI 从设备。
- helper 固定使用 SPI mode 0、8 bits per word，并按配置 speed/loops/len 发起 `SPI_IOC_MESSAGE(1)`。

### 8. PCIe

列出的 case：

```text
pcie_init
```

典型命令：

```sh
DT_PCIE_MIN_DEVICES=1 driver-tests run pcie
DT_PCIE_MIN_DEVICES=2 driver-tests run pcie_init
```

测试内容：

- 打开 `/sys/bus/pci/devices`。
- 统计枚举到的 PCIe 设备数量。
- 读取每个设备的 `resource`，统计至少包含一个有效 BAR 的设备数量。

如果设备数量低于 `DT_PCIE_MIN_DEVICES`，结果为 `NEEDS_HW`。

## 九、直接调用 helper

一般使用 `driver-tests`，不要直接调用 helper；直接调用适合调试单个底层接口。helper 子命令如下：

```text
driver-test-helper uart DEV BAUD STOPBITS PARITY LOOPS TIMEOUT_MS PAYLOAD
driver-test-helper gpio-toggle GPIO LOOPS
driver-test-helper gpio-edge IN_GPIO OUT_GPIO EDGE TRANSITIONS DELAY_US
driver-test-helper can-rw IFACE BITRATE LOOPS TIMEOUT_MS MODE
driver-test-helper tcp-http HOST PORT PATH TIMEOUT_MS
driver-test-helper udp-echo HOST PORT TIMEOUT_MS MESSAGE
driver-test-helper raw-eth IFACE DST_MAC ETHERTYPE TIMEOUT_MS LOOPS
driver-test-helper timer PERIOD_US COUNT MODE TOLERANCE_PCT
driver-test-helper rtc-read-set DEV YEAR MON MDAY HOUR MIN SEC SLEEP_S
driver-test-helper rtc-invalid DEV
driver-test-helper spi-loop DEV SPEED_HZ LOOPS LEN
driver-test-helper pcie-scan MIN_DEVICES
```

helper 退出码：

| 退出码 | 含义 |
| --- | --- |
| `0` | `PASS` |
| `1` | `FAIL` |
| `2` | `SKIP` |
| `3` | `NEEDS_HW` |
| `4` | 用法错误 |

`driver-tests` 会把 helper 的 `0..3` 映射成统一状态。helper 返回其他退出码时，Shell runner 会按 `FAIL` 处理。

## 十、推荐验收流程

1. 记录硬件信息：板卡版本、启动镜像、DTS/defconfig commit、外设接线、主机系统和网卡。
2. 构建并启动新镜像。
3. 板端执行：

   ```sh
   driver-tests detect
   driver-tests list
   ```

4. 先跑无需复杂外设的 smoke test：

   ```sh
   driver-tests run timer
   driver-tests run rtc_invalid
   driver-tests run pcie
   ```

5. 按外设接线逐项跑 UART/GPIO/CAN/Ethernet/SPI。
6. 保存完整串口日志，尤其是 summary 和所有 `FAIL`、`SKIP`、`NEEDS_HW` 行。
7. 对正式验收，逐项解释 `SKIP` 和 `NEEDS_HW`：是硬件未连接、DTS 未启用、需要人工确认，还是应当转为缺陷。

## 十一、常见问题

### `driver-tests: not found`

检查启动镜像是否包含更新后的 initramfs，确认 `initramfs.list` 中有 `/usr/bin/driver-tests`，并重新构建镜像。

### `helper not found: /usr/bin/driver-test-helper`

先构建 helper：

```bash
source ./setenv
make -C tools/tl3588-driver-tests
```

然后重新构建包含 initramfs 的启动镜像。

### `SKIP` 是否表示失败？

不一定。`SKIP` 表示当前系统缺少接口或默认配置没有启用该项。例如基础 DTS 没有 spidev 时，SPI 默认 `SKIP` 是预期结果。正式验收时需要说明每个 `SKIP` 的原因。

### `NEEDS_HW` 是否表示失败？

不一定。`NEEDS_HW` 表示脚本无法在当前条件下完成强校验，常见原因是没有接线、没有 peer、没有外部信号源、需要人工测量或需要断电重启流程。正式验收时，如果硬件和 peer 都已正确准备，仍出现 `NEEDS_HW`，应按问题继续排查。

### Ethernet TCP/UDP 不通

优先检查：

- 主机网卡 IP 是否是 `192.168.1.233/24` 或板端配置是否指向了实际主机 IP。
- 板端 `DT_ETH_IFACE` 是否正确。
- `driver-tests detect` 中对应 `ethX` 是否存在且 link up。
- 防火墙是否拦截 TCP `8080` 或 UDP `10007`。
- 主机端 `ethernet-peer.py` 是否正在运行。

### CAN 没有收到帧

优先检查：

- CANH/CANL 是否接反。
- 两端 bitrate 是否一致。
- 总线两端是否有合适终端电阻。
- transceiver 是否供电并退出 standby。
- `DT_CAN0`/`DT_CAN1` 是否对应实际接口名。

### GPIO 编号不确定

先查看：

```sh
ls /dev/gpiochip*
ls /sys/class/gpio
```

根据当前 gpiochip base、DTS pin 和内核导出的 gpiochip 信息换算 Linux 全局 GPIO 编号。若 GPIO 被专用驱动占用，sysfs export 可能失败。

### SPI 一直 SKIP

基础 DTS 没有暴露 spidev，`DT_SPI_DEV` 默认为空是预期行为。需要测试 SPI 时，使用测试 DTB 暴露 `/dev/spidevX.Y`，并设置：

```sh
DT_SPI_DEV=/dev/spidevX.Y driver-tests run spi
```

### 长时间用例没有执行

`timer_long` 和 `can_long` 默认关闭。需要显式启用：

```sh
DT_ENABLE_LONG_TESTS=1 driver-tests run timer_long
DT_ENABLE_LONG_TESTS=1 driver-tests run can_long
```
