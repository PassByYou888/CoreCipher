# CoreCipher 平台、编译器与兼容性说明

> 适用项目：`CoreCipher`（GitHub：`PassByYou888/CoreCipher`）
> 本文件由 2026-12-24 表面合规补齐；本轮**未重新编译**，以下为 README、构建清单与目录树记录口径。

## 1. 摘要

- 项目定位：CoreCipher — A Comprehensive Delphi and FPC Cryptography Library
- 主要实现语言：Pascal
- README 记录的运行/构建平台：Windows（Delphi / Lazarus / FPC）；Linux（FPC / 命令行或跨平台内核）；macOS
- 统一结论：本轮未重新执行平台编译与运行验证；对外仅陈述仓库已有文档记录，未记录的平台不宣称已支持。

## 2. 兼容性分级

- L1 运行级验证：有构建并运行的明确记录。
- L2 编译级验证：有编译通过的明确记录。
- L3 源码可用、未记录实测：源码面向该目标，但未验证。
- L4 明确不支持/不适用：README 或构建脚本明确排除。

## 3. 已验证环境（文档记录）

| 平台 / 工具链 | 状态 | 依据 |
|---|---|---|
| Windows（Delphi / Lazarus / FPC） | 文档记录，本轮未复核 | README / 构建清单 |
| 其他平台（Linux / macOS / ARM / 移动端等） | 未验证或未声明 | 以仓库构建脚本与源码条件编译为准 |

## 4. 限制与说明

- 本项目不是跨平台兼容性担保；跨平台使用前请在目标环境自行构建与测试。
- 依赖外部二进制、DLL 或模型时，需同时满足其上游平台与许可要求。
- 未列出的编译器版本或架构按 L3（源码可用、未记录实测）处理。
---

## 5. 2026-12-29 现代密码套件验证补充

本节仅针对 2.0.0 现代密码套件（`TModernCrypto` / `ICryptoAead`）的实际构建与运行结果，历史套件的平台声明仍以上文与 README 为准。

| 环境 | 级别 | 实测结果 |
|---|---|---|
| Windows x64 + FPC 3.2.2 | L1 | 编译并运行 `TestCoreCipher`：997/997 PASS |
| Windows x64 + Lazarus 4.8 `lazbuild` | L1 | 编译并运行 `TestCoreCipher`：997/997 PASS |
| Windows x64 + Delphi 13 | L1 | 编译并运行 `TestCoreCipher`：997/997 PASS |
| Linux / macOS / ARM | L3 | 本轮未编译、未运行，按源码可用处理 |

验证范围：内建 KAT（哈希、MAC、KDF、AES/GCM、GCM-SIV、ChaCha20-Poly1305、Ascon、SM3/SM4、X25519、Ed25519、SM2、ML-KEM、ML-DSA、SLH-DSA）、负向篡改/长度拒绝、SLH-DSA 12 组确定性向量、每 AEAD 1,000 组随机往返，以及 8 线程并发压力测试。
