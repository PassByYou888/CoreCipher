# CoreCipher — A Comprehensive Delphi and FPC Cryptography Library

> **Z 系开源项目导航**：本项目属于 Z 系开源生态。项目入口 [zpascal.net/](https://zpascal.net/) · 能力与下载总览 [zpascal.net](https://zpascal.net/) · 桌面工作台 [Z-Studio](https://zpascal.net/zstudio.html) · 开源主页 [GitHub @PassByYou888](https://github.com/PassByYou888) · 问题反馈 [Issues](https://github.com/PassByYou888/CoreCipher/issues)


> **Development philosophy: human-centered, AI-assisted.** All of Lao Zhang's projects follow this principle: without AI, people can still competently take over and continue the existing development. For example, you can take a repository's code and carry on development completely independently of AI, relying on the source code, documentation and standard engineering workflows; AI is a force that accelerates development, not a barrier to taking over a project.

CoreCipher is a high‑performance, cross‑platform cryptography library for Delphi and Free Pascal (FPC). It provides a unified interface for a wide range of cryptographic primitives—block ciphers, stream ciphers, hash functions, and password‑based key derivation—all of which have been fully standardized and verified against official reference vectors.

---

## What's New in This Release

The library has undergone a major overhaul, with all algorithms standardized and validated. Key changes include:

- **Full standardization** – Every hash function and symmetric cipher now conforms to its official specification and passes standard test vectors.
- **Expanded algorithm suite** – New algorithms have been added alongside the existing ones, with a consistent, unified API.
- **Cross‑platform improvements** – Enhanced support for Delphi and FPC on Windows, Linux, macOS, iOS, and Android.
- **Parallel execution** – Optional parallel processing for block ciphers when compiled with the `Parallel` define.
- **Cleaner codebase** – Removed unused types and legacy aliases; all code uses `CopyPtr`/`FillPtr` instead of `Move`/`FillChar` for better portability and optimization safety.

---

## Standardized Hash Functions

All hash functions below are fully standardized and validated against RFC, FIPS, or ITU‑T reference values.

- **Algorithm** — Standard, output Output Size
- **MD5** — RFC 1321, output 128 bits
- **SHA‑1** — FIPS 180‑4, output 160 bits
- **SHA‑256** — FIPS 180‑4, output 256 bits
- **SHA‑512** — FIPS 180‑4, output 512 bits
- **SHA3‑224** — FIPS 202, output 224 bits
- **SHA3‑256** — FIPS 202, output 256 bits
- **SHA3‑384** — FIPS 202, output 384 bits
- **SHA3‑512** — FIPS 202, output 512 bits
- **SHAKE128** — FIPS 202, output Extendable
- **SHAKE256** — FIPS 202, output Extendable
- **CRC16** — ITU‑T, output 16 bits
- **CRC32** — IEEE 802.3, output 32 bits
- **ELF** — Public domain, output 32 bits
- **ELF64** — Public domain, output 64 bits
- **Mix128** — Public domain, output 32 bits

The library also includes custom LMD‑family hashes (LMD‑16/32/64/128/256) for specialized use cases, but these are not part of any external standard.

---

## Standardized Symmetric Algorithms

All symmetric ciphers are standardized and validated against official test vectors (FIPS, NIST, or algorithm reference implementations).

- **Algorithm** — Standard; block size Block Size, key size Key Sizes
- **DES** — FIPS 46‑3; block size 64 bits, key size 64 bits
- **Triple DES (2‑key)** — NIST SP 800‑67; block size 64 bits, key size 128 bits
- **Triple DES (3‑key)** — NIST SP 800‑67; block size 64 bits, key size 192 bits
- **Blowfish** — Schneier 1993; block size 64 bits, key size 32–448 bits
- **AES‑128** — FIPS 197; block size 128 bits, key size 128 bits
- **AES‑192** — FIPS 197; block size 128 bits, key size 192 bits
- **AES‑256** — FIPS 197; block size 128 bits, key size 256 bits
- **Twofish** — AES submission; block size 128 bits, key size 128/192/256 bits
- **Serpent** — AES submission; block size 128 bits, key size 128/192/256 bits
- **MARS** — AES submission; block size 128 bits, key size 128/192/256 bits
- **RC6** — AES submission; block size 128 bits, key size 128/192/256 bits
- **Rijndael** — AES submission; block size 128 bits, key size 128/192/256 bits
- **XXTEA** — Corrected Block TEA; block size 512 bits, key size 128 bits

Additionally, the library provides LBC and LQC block ciphers, RNG32/RNG64 stream ciphers, and the LSC stream cipher—these are custom algorithms designed for the Z‑Framework.

---

## Compilation Guide for Delphi and Lazarus/FPC

CoreCipher is designed to be compiled directly in Delphi or Lazarus/FPC **without any external dependencies**. Simply add the library's source directory to your project's search path.

### Delphi

1. Open your project in Delphi (10.2 or later recommended).
2. Go to **Tools → Options → Environment Options → Delphi Options → Library**.
3. Add the CoreCipher source directory to the **Library path** for both Win32 and Win64 (and any other target platforms you need).
4. Ensure `Z.Core.pas` and `Z.Cipher.pas` are in the search path.
5. Compile your project. The library will be linked automatically.

### Lazarus / FPC

1. Open your project in Lazarus.
2. Go to **Project → Project Options → Compiler Options → Paths**.
3. Add the CoreCipher source directory to the **Other unit files (-Fu)** field.
4. If you use the `Parallel` define, ensure the required threading units are available.
5. Build your project. No additional packages are required.

The library supports Delphi 10.2 Update 2 and later, as well as FPC 3.0.4 and later. It has been tested on Windows (x86/x64), Linux (x86/x64/ARM), macOS, iOS, and Android.

---

## Supported Platforms

CoreCipher has been tested on the following platforms:

- Windows x86 + x64
- Android (ARMv6, ARMv7, ARMv8/AArch64)
- iOS (ARMv7, ARMv8/AArch64)
- macOS
- Ubuntu 16.04 / 18.04 (x86, x64, ARM32/NEON)
- Raspberry Pi 3 (Debian ARMv7)
- Windows CE / Windows 10 IoT (FPC 3.3.1)

---

## License

CoreCipher is released under an open‑source license. See the repository for details.

---

For full documentation, examples, and the latest updates, visit the GitHub repository: [https://github.com/PassByYou888/CoreCipher](https://github.com/PassByYou888/CoreCipher).

---

## Dependencies

- This repository is a standalone project and declares no mandatory dependency on other repositories in the family; toolchains, third-party components, models and other build/runtime requirements are described in the corresponding sections above.

---

## Technology Systems

Classified by source files:

- Core Library (S01)

---

## Code Statistics

- Code lines (non-empty, non-comment): 108,433
- Physical lines: 139,107
- Code files: 87
- Language breakdown: Pascal 108,018 (99.6%); ASM 415 (0.4%)
- Counting rules: code lines are non-empty, non-comment lines; binaries and form/project descriptor files are excluded.

---

## Hypothetical AI Regeneration Cost Estimate

> Note: This repository was not necessarily written entirely by AI; much of the code may be human-written. The figures below are only a hypothetical budget for regenerating the entire codebase with AI from scratch, not actual expenses. Based on December 2026 API list prices (1 USD ≈ 7.1 CNY), assuming daytime work (no DeepSeek off-peak discount) and, based on statistical estimates, an average of 3 or more failed attempts per project; here we conservatively assume 3 failures (1 success + 3 failed retries = 4 attempts in total), with 5x source tokens for input and 2x for output per attempt, excluding caching and Batch discounts.
>
> No project is conjured out of thin air: every project is built through repeated failures, setbacks, and retries, which is the normal way an AI agent develops software. Before agents and the AI era became mainstream, the author also frequently overturned his own designs and architectures; each overturn was a step forward, and each overturn meant starting over from scratch. Traces of this evolution can be seen in projects such as ZServer4D and in the path from ZNet to ZNetV2.

- Source size: about 1,315,435 tokens (estimated at 3.34 characters/token)
- Estimated token consumption: about 26,308,700 input tokens, about 10,523,480 output tokens
- DeepSeek (deepseek-v4-pro daytime): about ¥521 ($73.37)
- Claude (Claude Sonnet 5.5/5.6): about ¥1,121 ($158)
- GPT (GPT-6.2 Sol): about ¥1,121 ($158)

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

## About the author

**Lao Zhang (QQ: 600585)** — independent developer (PassByYou888), maintaining the Z-family open-source projects. Projects and feedback: <https://github.com/PassByYou888>.
