# driver-test-helper 按 Module 文件级解耦

## 需求整理

- 目标是把 tools/tl3588-driver-tests/driver-test-helper.c 从 1098 行单文件拆成按 docs/test-cases.yml 的 module 对应的多个 C 文件。
- 仍然保持 driver-test-helper 作为唯一板端 Native C helper 入口。
- 不改变 initramfs/usr/bin/driver-tests 调用协议：子命令名、参数、退出码、输出语义保持兼容。

## 推荐技术方案

- 拆分为：
    - driver-test-helper.c：只保留 main()、命令表、统一 usage/dispatch。
    - helper-common.h + common.c：退出码、say()、parse_long()、path_exists()、monotonic_us() 等公共工具。
    - netdev.c：CAN/Ethernet 共享的 if_index()、if_set_up() 等网络接口工具。
    - uart.c、gpio.c、can.c、ethernet.c、timer.c、rtc.c、spi.c、pcie.c：分别承载对应 module 的实现。
- 统一入口改为命令表：
    - 每个条目包含子命令名、handler 函数、usage 文本。
    - main() 遍历命令表分发，替代当前长 strcmp() 链。
- 模块边界：
    - 每个模块只暴露 cmd_*() 入口函数。

## 关键实现变更

- 更新 tools/tl3588-driver-tests/Makefile：
    - 从单源文件编译改为多 object 链接。
    - 保持输出仍为 ../../initramfs/usr/bin/driver-test-helper。
    - 保持 $(CROSS_COMPILE)gcc、-static -s。
- 保持 shell runner 和 initramfs file list 不需要改动，因为最终二进制路径不变。
- 保持全部现有子命令兼容：
    - uart
    - gpio-toggle
    - gpio-edge
    - can-rw
    - tcp-http
    - udp-echo
    - raw-eth
    - timer
    - rtc-read-set
    - rtc-invalid
    - spi-loop
    - pcie-scan

## 测试计划

- 构建验证：
    - source ./setenv && make -C tools/tl3588-driver-tests clean
    - source ./setenv && make -C tools/tl3588-driver-tests
    - file initramfs/usr/bin/driver-test-helper 确认为 aarch64 静态二进制。
- 接口兼容验证：
    - driver-test-helper 无参数仍输出 usage 并返回 usage 码。
    - 每个子命令缺参时输出原有 usage。
    - initramfs/usr/bin/driver-tests run spi 等已有 runner 调用无需修改。
- 回归验证：
    - sh -n initramfs/usr/bin/driver-tests
    - 可选运行 driver-tests detect、driver-tests run timer 做无需外设的 smoke test。

## 已锁定决策

- 拆分粒度：按 module 拆分。
- 统一入口：使用命令表。
- 共享接口：使用单个 common 头文件，模块内部函数保持私有。