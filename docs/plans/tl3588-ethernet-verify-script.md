# 跨平台 TL3588 Ethernet 验证脚本方案

## 需求整理
- 编写主机侧 `python3` 脚本，验证 TL3588 板端执行 `tools/tl3588-driver-tests/ethernet.c`
相关测试后的真实网络行为。
- 脚本必须能在 Ubuntu 和 Windows 正常运行。
- 采用标准库优先方案：TCP/UDP 在 Ubuntu 和 Windows 都验证；raw Ethernet 仅在 Ubuntu/Linux
通过 `AF_PACKET` 完整验证，Windows 明确标记为 unsupported，不崩溃。

## 关键实现
- 新增 `tools/tl3588-driver-tests/host/ethernet-peer.py`。
- 脚本提供：
- TCP HTTP 服务：验证板端 HTTP GET，并返回简单响应。
- UDP echo 服务：验证 `tl3588-udp-test` payload，并回显。
- Linux raw Ethernet echo：监听指定 `--iface`、`--ethertype`，收到 `tl3588-driver-test`
后回发，用于板端统计延迟。
- 默认端口改为高端口，避免 Ubuntu/Windows 低端口权限问题：
- TCP 默认 `8080`
- UDP 默认 `10007`
- 脚本启动后打印板端命令，例如：
- `DT_TCP_HOST=<host-ip> DT_TCP_PORT=8080`
- `DT_UDP_HOST=<host-ip> DT_UDP_PORT=10007`
- Linux 下额外打印 `DT_ETH_DST_MAC=<host-mac>` 和 raw 相关配置。
- Windows 下 raw 验证状态输出为 `UNSUPPORTED`；默认不因 raw unsupported 导致脚本异常退
出。增加 `--require-raw`，需要完整三项验证时让 Windows 返回失败。

## 板端配套修改
- 增强 `raw-eth` 从“只发送”变为“发送并等待 echo 回包、统计延迟”：
- 新参数：`raw-eth IFACE DST_MAC ETHERTYPE TIMEOUT_MS LOOPS`
- payload 带固定标识和序号。
- 收到匹配 ethertype、MAC、payload、seq 的 echo 后输出 `latency_us min/avg/max`。
- 更新 `initramfs/usr/bin/driver-tests`：
- `run_eth_raw` 传入 `DT_NET_TIMEOUT_MS` 和新增 `DT_ETH_RAW_LOOPS`。
- 更新 `initramfs/etc/driver-tests.conf`：
- 新增 `DT_ETH_RAW_LOOPS=1`。
- TCP/UDP 默认端口仍可保留，但 Python 脚本会提示用环境变量覆盖为高端口。

## 测试计划
- Python 静态检查：
- Ubuntu/Windows 均运行 `python3 -m py_compile tools/tl3588-driver-tests/host/ethernet-
peer.py`。
- Ubuntu 主机验证：
- 运行脚本并启用 raw。
- TL3588 执行脚本打印的 `driver-tests run ethernet` 命令。
- 期望 TCP、UDP、raw 均 PASS，raw 输出延迟统计。
- Windows 主机验证：
- 运行同一脚本。
- TL3588 执行 TCP/UDP 用例或 `driver-tests run ethernet` 时不配置 raw 目标 MAC。
- 期望 TCP、UDP PASS，raw 在主机 summary 中为 `UNSUPPORTED` 或板端按配置跳过/NEEDS_HW。
- Helper 构建验证：
- `source ./setenv && make -C tools/tl3588-driver-tests`

## 假设
- 不引入 Scapy/Npcap 等外部依赖。
- Windows “可正常运行”定义为脚本可启动、TCP/UDP 可验证、raw 明确报告不支持。
- 完整 raw 收发和延迟统计需要在 Ubuntu/Linux 主机上执行。
