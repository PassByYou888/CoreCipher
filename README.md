# CoreCipher — 面向 Delphi 与 FPC 的全能密码学库

> **Z 系开源项目导航**：本项目属于 Z 系开源生态。项目入口 [zpascal.net](https://zpascal.net/) · 能力与下载总览 [zpascal.net](https://zpascal.net/) · 桌面工作台 [Z-Studio](https://zpascal.net/zstudio.html) · 开源主页 [GitHub @PassByYou888](https://github.com/PassByYou888) · 问题反馈 [Issues](https://github.com/PassByYou888/CoreCipher/issues)

> 中文版：[README.md](README.md) | English version: [README_en.md](README_en.md)

> **开发理念：以人类为中心，借助 AI 的力量。** 老张的所有项目都坚持这一原则：离开 AI 之后，人类仍然可以胜任并接手现有的开发。例如，你现在使用一个仓库的代码继续开发，可以完全脱离 AI，依靠源码、文档和常规工程流程独立完成；AI 只是加速开发的力量，不是接手项目的门槛。

CoreCipher 是一个面向 Delphi 与 Free Pascal（FPC）的高性能、跨平台密码学库。它为大量密码学原语提供统一接口——分组密码、流密码、哈希函数以及基于口令的密钥派生——所有算法均已完成标准化，并通过官方参考测试向量验证。

---

## 本次发布的新变化

本库经历了一次大改版，所有算法均已标准化并通过验证。主要变化包括：

- **全面标准化**——每个哈希函数与对称密码现在都符合其官方规范，并通过标准测试向量。
- **算法套件扩充**——在原有算法之外新增了多种算法，并提供一致、统一的 API。
- **跨平台改进**——增强了对 Windows、Linux、macOS、iOS 与 Android 上 Delphi 与 FPC 的支持。
- **并行执行**——使用 `Parallel` 条件编译时，分组密码可选择启用并行处理。
- **代码库更整洁**——移除了未使用的类型与遗留别名；全部代码改用 `CopyPtr`/`FillPtr` 替代 `Move`/`FillChar`，以获得更好的可移植性与优化安全性。

---

## 标准化哈希函数

下列哈希函数均已完全标准化，并通过 RFC、FIPS 或 ITU‑T 参考值验证。

- **算法** — 标准，输出长度
- **MD5** — RFC 1321，输出 128 位
- **SHA‑1** — FIPS 180‑4，输出 160 位
- **SHA‑256** — FIPS 180‑4，输出 256 位
- **SHA‑512** — FIPS 180‑4，输出 512 位
- **SHA3‑224** — FIPS 202，输出 224 位
- **SHA3‑256** — FIPS 202，输出 256 位
- **SHA3‑384** — FIPS 202，输出 384 位
- **SHA3‑512** — FIPS 202，输出 512 位
- **SHAKE128** — FIPS 202，输出可扩展
- **SHAKE256** — FIPS 202，输出可扩展
- **CRC16** — ITU‑T，输出 16 位
- **CRC32** — IEEE 802.3，输出 32 位
- **ELF** — 公有领域，输出 32 位
- **ELF64** — 公有领域，输出 64 位
- **Mix128** — 公有领域，输出 32 位

本库还包含面向专用场景的自定义 LMD 系列哈希（LMD‑16/32/64/128/256），但这些算法不属于任何外部标准。

---

## 标准化对称算法

所有对称密码均已完成标准化，并通过官方测试向量（FIPS、NIST 或算法参考实现）验证。

- **算法** — 标准；分组长度，密钥长度
- **DES** — FIPS 46‑3；分组 64 位，密钥 64 位
- **Triple DES（2 密钥）** — NIST SP 800‑67；分组 64 位，密钥 128 位
- **Triple DES（3 密钥）** — NIST SP 800‑67；分组 64 位，密钥 192 位
- **Blowfish** — Schneier 1993；分组 64 位，密钥 32–448 位
- **AES‑128** — FIPS 197；分组 128 位，密钥 128 位
- **AES‑192** — FIPS 197；分组 128 位，密钥 192 位
- **AES‑256** — FIPS 197；分组 128 位，密钥 256 位
- **Twofish** — AES 候选算法；分组 128 位，密钥 128/192/256 位
- **Serpent** — AES 候选算法；分组 128 位，密钥 128/192/256 位
- **MARS** — AES 候选算法；分组 128 位，密钥 128/192/256 位
- **RC6** — AES 候选算法；分组 128 位，密钥 128/192/256 位
- **Rijndael** — AES 候选算法；分组 128 位，密钥 128/192/256 位
- **XXTEA** — 修正版 Block TEA；分组 512 位，密钥 128 位

此外，本库还提供 LBC 与 LQC 分组密码、RNG32/RNG64 流密码以及 LSC 流密码——这些是为 Z‑Framework 设计的自定义算法。

---

## Delphi 与 Lazarus/FPC 编译指南

CoreCipher 可直接在 Delphi 或 Lazarus/FPC 中编译，**不依赖任何外部库**。只需将本库源码目录加入项目的搜索路径即可。

### Delphi 下编译

1. 在 Delphi 中打开你的项目（建议 10.2 或更高版本）。
2. 打开 **Tools → Options → Environment Options → Delphi Options → Library**。
3. 将 CoreCipher 源码目录加入 Win32 与 Win64（以及你需要的其他目标平台）的 **Library path**。
4. 确认 `Z.Core.pas` 与 `Z.Cipher.pas` 位于搜索路径中。
5. 编译项目，本库会被自动链接。

### Lazarus / FPC 下编译

1. 在 Lazarus 中打开你的项目。
2. 打开 **Project → Project Options → Compiler Options → Paths**。
3. 将 CoreCipher 源码目录加入 **Other unit files (-Fu)** 一栏。
4. 如果使用 `Parallel` 条件编译，请确认所需的线程单元可用。
5. 构建项目。无需额外包。

本库支持 Delphi 10.2 Update 2 及更高版本，以及 FPC 3.0.4 及更高版本。已在 Windows（x86/x64）、Linux（x86/x64/ARM）、macOS、iOS 与 Android 上测试通过。

---

## 支持的平台

CoreCipher 已在以下平台测试：

- Windows x86 + x64
- Android（ARMv6、ARMv7、ARMv8/AArch64）
- iOS（ARMv7、ARMv8/AArch64）
- macOS
- Ubuntu 16.04 / 18.04（x86、x64、ARM32/NEON）
- Raspberry Pi 3（Debian ARMv7）
- Windows CE / Windows 10 IoT（FPC 3.3.1）

---

## 许可

CoreCipher 以开源许可发布，详情请见仓库。

---

完整文档、示例与最新更新，请访问 GitHub 仓库：[https://github.com/PassByYou888/CoreCipher](https://github.com/PassByYou888/CoreCipher)。

---

## 项目依赖关系

- 本仓库为独立项目，不声明对其他同族仓库的强制依赖；工具链、第三方组件、模型以及其他构建/运行要求见上文相应章节。

---

## 技术体系构成

按源码文件归类：

- 基础库体系（S01）

---

## 代码量统计

- 代码行（非空、非注释）：108,433 行
- 物理行：139,107 行
- 代码文件：87 个
- 语言构成：Pascal 108,018 行（99.6%）；ASM 415 行（0.4%）
- 统计口径：代码行为非空且非注释行，不统计二进制、窗体与工程描述文件。

---

## AI 重生成成本假设估算

> 说明：本仓库代码不一定是全部由 AI 生成，很多可能由人工编写；以下仅为“如果本项目全部代码由 AI 从零重新生成”的假设性估算，不代表实际发生费用。价格按 2026 年 12 月 API 标价（1 美元 ≈ 7.1 元人民币）；假设白天工作（不使用 DeepSeek 夜间空闲折扣），按统计学估算，平均每个项目会失败 3 次以上；这里按 3 次失败保守计算（1 次成功 + 3 次失败重试，共 4 次尝试），每轮尝试按源码 token 的输入 5 倍、输出 2 倍计算，不含缓存与 Batch 折扣。
>
> 所有项目都不是凭空造出来的，而是在反反复复的失败、跌倒与重试中不断尝试做出来的，这也是 AI 智能体开发项目的常态。在智能体与 AI 时代普及之前，作者经常推翻自己的设计与架构；每一次推翻都是一次进步，每一次推翻也都是从头再来。大家可以从 ZServer4D，以及从 ZNet 到 ZNetV2 等项目的演进中看到这种蛛丝马迹。

- 源码规模：约 1,315,435 tokens（按 3.34 字符/token 抽样换算）
- 假设 token 消耗：输入约 26,308,700 tokens、输出约 10,523,480 tokens
- DeepSeek（deepseek-v4-pro 白天价）：约 ¥521（$73.37）
- Claude（Claude Sonnet 5.5/5.6）：约 ¥1,121（$158）
- GPT（GPT-6.2 Sol）：约 ¥1,121（$158）

---

## 授权与法律风险自评清单

> 本清单为工程自评，不构成法律意见，也不构成权利无瑕疵担保；使用或分发前请阅读根 `LICENSE`、`THIRD_PARTY_NOTICES.md` 与 `LICENSES/`。

- **根许可**：MIT（见根目录 `LICENSE`）；第三方组件（如有）保留其原许可。
- **源码再分发**：保留根 `LICENSE`、版权声明、源文件头归属与第三方许可提示；修改第三方文件须保留原声明并注明修改。
- **二进制与模型分发**：随包附带本仓库的许可与第三方声明；若 Release 附件包含第三方库/模型，按上游要求附带其许可全文与归属。
- **商业/闭源分发**：可保留版权与许可声明后使用原创部分；如包含 GPL/LGPL/专有第三方文件，须先逐项核对其义务并替换或取得授权。
- **专利与标准**：如涉及编解码、算法、模型或行业标准，仓库许可不授予专利许可，商业分发前自行做 FTO/专利评估。
- **无担保**：软件按“现状”提供，不附带适销性、特定用途适用性或不侵权担保，使用风险自担。
- **结论**：如不能接受上述任一残余风险，请先替换相关组件、取得授权或停止使用/分发。

## 关于作者

**老张（QQ: 600585）** — 独立开发者（PassByYou888），长期维护 Z 系开源项目。项目与反馈：<https://github.com/PassByYou888>。
