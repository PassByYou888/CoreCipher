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
- **现代密码套件 2.0.0**——通过 `TModernCrypto` 门面与统一 `ICryptoAead` 接口新增 FIPS/RFC 现代密码原语，内建 KAT 已接入 `TestCoreCipher`。

---

## 现代密码套件（v2.0.0）

`TModernCrypto`（声明于 `Z.Cipher.intf_Modern.inc`，由 `Z.Cipher.pas` 发布）提供自包含、纯 Object Pascal 实现的现代密码学能力。固定长度输入会严格校验；认证失败返回 `False` 且不泄露部分明文；校验路径采用常量时间比较；套件不使用全局可变状态，可被多个线程并发调用。

支持的算法家族：

| 家族 | 算法 / 变体 | 标准 |
|---|---|---|
| 哈希与 MAC | SHA-2、SHA-3、SHAKE、BLAKE2b、SM3、HMAC | FIPS 180-4/202、RFC 7693、RFC 2104 |
| 口令 KDF | HKDF-SHA256、PBKDF2-SHA256、scrypt、Argon2id | RFC 5869、RFC 8018、RFC 7914、RFC 9106 |
| AES | AES-128/192/256 ECB/CTR、AES-GCM/SIV | FIPS 197、SP 800-38D、RFC 8452 |
| ChaCha20-Poly1305 | ChaCha20、Poly1305、AEAD 构造 | RFC 8439 |
| X25519 / Ed25519 | Curve25519 DH 与 Ed25519 签名 | RFC 7748、RFC 8032 |
| SM2 / SM3 / SM4 | SM2 签名/验签/加解密、SM3、SM4 ECB/GCM | GM/T 0003、GM/T 0004、GB/T 32907 |
| Ascon | Ascon-AEAD128 与 Ascon-Hash256 | NIST SP 800-232 |
| ML-KEM | ML-KEM-512、ML-KEM-768、ML-KEM-1024 | FIPS 203 |
| ML-DSA | ML-DSA-44、ML-DSA-65、ML-DSA-87 | FIPS 204 |
| SLH-DSA | 12 组：SHA2/SHAKE x 128/192/256 x s/f | FIPS 205 |
| 统一 AEAD | AES-GCM/SIV、ChaCha20-Poly1305、Ascon、SM4-GCM | `ICryptoAead` |

### 快速开始

```pascal
uses SysUtils, Z.Cipher;

var
  Key, Nonce, Plain, CipherText, Tag, Recovered: TBytes;
  AEAD: ICryptoAead;
begin
  Key := TModernCrypto.SecureRandom(32);
  Nonce := TModernCrypto.SecureRandom(12);
  SetLength(Plain, 4);
  Plain[0] := 1; Plain[1] := 2; Plain[2] := 3; Plain[3] := 4;

  AEAD := TModernCrypto.CreateAead(caAES256GCM);
  CipherText := AEAD.Seal(Key, Nonce, nil, Plain, Tag);
  if not AEAD.Open(Key, Nonce, nil, Tag, CipherText, Recovered) then
    raise Exception.Create('AEAD authentication failed');
end;
```

后量子密钥封装与签名使用同一个门面：

```pascal
var
  PK, SK, CT, SharedSecret, RecoveredSecret: TBytes;
  Signature: TBytes;
  OK: Boolean;
begin
  OK := TModernCrypto.MLKEM_KeyGen(caMLKEM768, PK, SK);
  OK := OK and TModernCrypto.MLKEM_Encaps(caMLKEM768, PK, CT, SharedSecret);
  OK := OK and TModernCrypto.MLKEM_Decaps(caMLKEM768, SK, CT, RecoveredSecret);

  OK := OK and TModernCrypto.MLDSA_KeyGen(caMLDSA65, PK, SK);
  OK := OK and TModernCrypto.MLDSA_Sign(caMLDSA65, SK, Plain, Signature);
  OK := OK and TModernCrypto.MLDSA_Verify(caMLDSA65, PK, Plain, Signature);
end;
```

### 验证与内建已知答案测试（KAT）

发布自测入口为 `Z.Cipher.pas` 中的 `TestCoreCipher`。它会运行历史测试矩阵与现代已知答案测试（`ZModRunModernKAT`），并输出最终通过/失败汇总。当前验证结果：

- **FPC 3.2.2（Windows x64）：** `Total tests: 997 / Passed: 997 / Failed: 0 / Overall: PASS`（约 16 秒）。
- **Lazarus 4.8 `lazbuild`（Windows x64）：** `997 / 997 PASS`，KAT 期望值逐字节一致。
- **Delphi 13（Windows x64）：** `997 / 997 PASS`，KAT 期望值逐字节一致。
- **现代 KAT 覆盖：** SHA-256/512、SHA3-256/512、SHAKE128/256、BLAKE2b、SM3、HMAC-SHA256、HKDF-SHA256、PBKDF2-HMAC-SHA256、scrypt、Argon2id、AES-ECB/CTR/GCM、AES-GCM-SIV 128/256、Poly1305、ChaCha20-Poly1305、Ascon-Hash/AEAD128、SM3/SM4、SM4-GCM、X25519、Ed25519、SM2、ML-KEM 512/768/1024、ML-DSA 44/65/87、SLH-DSA SHA2-128f/SHAKE128f。
- **负向测试：** 非法密钥、nonce、tag 长度被拒绝；被篡改的密文、tag、签名与 KEM 密文被拒绝；不支持的 AEAD 标识返回 `nil`。
- **扩展测试：** SLH-DSA 全部 12 组参数通过确定性向量；每种 AEAD 完成 1,000 组随机往返；8 个 `TCompute` 并发工作线程同时执行 AES-128-GCM、ML-KEM-768、ML-DSA-44，8/8 全部成功。

### 性能基线

单线程 CPU 环境、FPC 3.2.2 `-O2`（Windows x64）实测。以下数据记录为回归基线，不构成跨硬件性能保证。AEAD 吞吐量按 64 KiB 明文计一次，对应 Seal + Open 一次组合。

| 哈希 / MAC（32 KiB 输入） | 吞吐（MB/s） |
|---|---:|
| SHA-256 | 34.1 |
| SHA-512 | 60.4 |
| SHA3-256 | 53.9 |
| SHA3-512 | 30.1 |
| SHAKE128 | 60.2 |
| SHAKE256 | 40.9 |
| BLAKE2b-512 | 42.7 |
| SM3 | 17.1 |
| HMAC-SHA256 | 18.0 |
| HMAC-SHA512 | 27.0 |
| Ascon-Hash256 | 15.1 |

| AEAD（64 KiB，Seal + Open） | 吞吐（MB/s） |
|---|---:|
| AES-128-GCM | 10.4 |
| AES-192-GCM | 10.5 |
| AES-256-GCM | 9.3 |
| AES-128-GCM-SIV | 9.0 |
| AES-256-GCM-SIV | 9.7 |
| ChaCha20-Poly1305 | 12.8 |
| Ascon-AEAD128 | 17.1 |
| SM4-GCM | 6.1 |

| 操作 / KDF | 参数 | 单次耗时 |
|---|---|---:|
| scrypt | N=1024, r=8, p=1 | 34.350 ms |
| Argon2id | t=2, m=64 KiB, p=1 | 1.550 ms |
| X25519 基点标量乘 | RFC 7748 base point | 2.425 ms |
| Ed25519 签名 + 验签 | 32 字节消息 | 10.930 ms |
| SM2 签名 + 验签 | SM3、默认 ID、32 字节密钥 | 13.140 ms |
| ML-KEM-512 密钥生成+封装+解封装 | FIPS 203 | 1.567 ms |
| ML-KEM-768 密钥生成+封装+解封装 | FIPS 203 | 2.600 ms |
| ML-KEM-1024 密钥生成+封装+解封装 | FIPS 203 | 3.633 ms |
| ML-DSA-44 签名 + 验签 | FIPS 204 | 10.950 ms |
| ML-DSA-65 签名 + 验签 | FIPS 204 | 12.500 ms |
| ML-DSA-87 签名 + 验签 | FIPS 204 | 15.650 ms |
| SLH-DSA-SHA2-128f 签名 + 验签 | FIPS 205 | 460.500 ms |
| SLH-DSA-SHAKE128f 签名 + 验签 | FIPS 205 | 359.500 ms |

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

CoreCipher 以 MIT 许可发布（见根目录 `LICENSE` 与 `LICENSE_OVERVIEW.md`）。历史组件保留各自的上游声明（例如 Blowfish 源自 mbed TLS 的 Apache-2.0 代码，MD5 汇编使用 MPL-2.0 / LGPL-3.0-or-later 双许可代码）。现代 2.0.0 套件为本仓库内纯 Object Pascal 实现。

---

完整文档、示例与最新更新，请访问 GitHub 仓库：[https://github.com/PassByYou888/CoreCipher](https://github.com/PassByYou888/CoreCipher)。

---

## 项目依赖关系

- 本仓库为独立项目，不声明对其他同族仓库的强制依赖；工具链、第三方组件、模型以及其他构建/运行要求见上文相应章节。
- 现代套件仅依赖 `Source/` 中的 `Z.Core.pas` 与 `Z.Cipher.pas`（及其 `.inc` 伴随文件），不使用外部 C 库或运行时包。
- 现代套件版本：`2.0.0`（`TModernCrypto.Version`）；已在 Windows x64 上通过 FPC 3.2.2、Lazarus 4.8、Delphi 13 验证；历史套件保留“支持的平台”章节所列平台支持。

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
