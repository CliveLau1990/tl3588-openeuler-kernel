# TL3588 Initramfs Driver Test Suite

## 需求整理

- 基于 docs/test-cases.yml 实现 Linux 5.10 驱动级测试入口，运行环境是纯 BusyBox initramfs。
- 测试由 Shell 负责编排、参数读取和结果汇总；Native C helper 负责 termios、ioctl、poll、SocketCAN、packet socket、timerfd 等 BusyBox 不擅长的底层操作。
- 第一版按“自动化优先”验收：能自动判定的输出 PASS/FAIL，需要外部接线、PC 工具或无法由通用 userspace 接口证明的输出 NEEDS_HW 或 SKIP。

## 推荐方案

- 新增 initramfs 测试入口：/usr/bin/driver-tests，支持：
    - driver-tests list
    - driver-tests run all
    - driver-tests run uart|gpio|can|ethernet|timer|rtc|spi|pcie
    - driver-tests run <case-id>
- 新增默认配置 /etc/driver-tests.conf，保存 UART 设备、GPIO 输入/输出编号、CAN 接口、Ethernet peer、RTC、SPI、PCIe 预期等参数；脚本允许环境变量覆盖。
- 新增 C helper：/usr/bin/driver-test-helper，提供 uart/gpio/can/net/timer/rtc/spi/pcie 子命令。
- 更新 initramfs.list，把测试脚本、配置和 helper 纳入 initramfs；保留 /init 默认进入 shell，不开机自动跑测试。
- 不改 DTS。SPI 只在发现 /dev/spidev* 且配置指定设备时运行；当前 DTS 未暴露 spidev，默认会 SKIP/NEEDS_HW。

## 用例映射

- UART：用 termios 覆盖波特率、停止位、校验位、open/close、多轮收发；不支持的“接收轮询+发送中断”等 RTOS 模式映射为 Linux 不适用并返回明确状态。
- GPIO：用 sysfs/cdev 做 open/close、高低电平、边沿 poll 计数；高/低电平“中断触发”和 250us 周期中断在通用 userspace 下不能严格证明，默认标记 NEEDS_HW 或做近似计数报告。
- CAN：用 rtnetlink 配置 bitrate/up/down，用 SocketCAN RAW 发送/接收标准帧、扩展帧、RTR、filter、timeout、nonblock、多 CAN 并发和 open/close。
- Ethernet：用 TCP/UDP socket 和 AF_PACKET raw frame 覆盖连接、HTTP GET、UDP echo、裸帧收发与延迟统计。
- Timer：用 timerfd/POSIX clock 测 10us、100us、1ms、1s、周期/单次/混合/长时间计数；微秒级用例输出实测 jitter，阈值放在配置里。
- RTC：用 /dev/rtcN ioctl 覆盖读写、非法值；断电保持为两阶段手动用例。
- SPI：用 spidev ioctl 做模式、bits、speed、loopback 数据一致性；无 spidev 时跳过。
- PCIe：用 /sys/bus/pci/devices 检查枚举、BAR resource、driver binding 和链路信息。

## 测试与验收

- 本地验证：helper 交叉编译成功；driver-tests list 能列出全部 YAML 映射用例；脚本通过 BusyBox ash 语法检查。
- 构建验证：source ./setenv，构建 helper，设置 CONFIG_INITRAMFS_SOURCE="initramfs.list"，运行 make olddefconfig 和 make tl3588-evm.img -j"$(nproc)"。
- 板端验收：启动 initramfs 后手动执行 driver-tests run all；记录每条用例的 PASS/FAIL/SKIP/NEEDS_HW、设备名、接线、peer 配置和关键统计。
- 默认决策：配置文件参数、手动命令入口、不改 DTS、自动化优先。