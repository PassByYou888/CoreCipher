{
 * ============================================================================
 * Z.Cipher.intf_Modern.inc
 *
 * Public interface of the modern cryptographic suite (FIPS 203/204/205,
 * FIPS 197/202, SP 800-38D, RFC 8439/8452/7748/8032/7914/9106, Ascon,
 * SM2/SM3/SM4 and the shared hash / MAC / KDF primitives).
 *
 * Design rules:
 *   - All public entry points live on the static facade class
 *     TModernCrypto so that callers never depend on internal include
 *     layout.
 *   - Byte strings are TBytes; fixed sizes are validated strictly.  A
 *     wrong key / nonce / tag length is a hard failure, never a silent
 *     truncation.
 *   - Verification paths run in constant time and do not early-exit.
 *   - No global mutable state is used, so all functions are safe to call
 *     concurrently from multiple threads.
 * ============================================================================
 * }

type
  {
   * Unified algorithm identifiers used by the modern API and by
   * TModernAead.
   *}
  TCryptoAlgId = (
    caNone,
    caAES128, caAES192, caAES256,
    caAES128GCM, caAES192GCM, caAES256GCM,
    caAES128GCMSIV, caAES256GCMSIV,
    caChaCha20Poly1305, caAsconAEAD128, caSM4GCM,
    caMLKEM512, caMLKEM768, caMLKEM1024,
    caMLDSA44, caMLDSA65, caMLDSA87,
    caSLHDSA_SHA2_128s, caSLHDSA_SHA2_128f,
    caSLHDSA_SHA2_192s, caSLHDSA_SHA2_192f,
    caSLHDSA_SHA2_256s, caSLHDSA_SHA2_256f,
    caSLHDSA_SHAKE128s, caSLHDSA_SHAKE128f,
    caSLHDSA_SHAKE192s, caSLHDSA_SHAKE192f,
    caSLHDSA_SHAKE256s, caSLHDSA_SHAKE256f,
    caEd25519, caX25519, caSM2, caSM3, caSM4,
    caScrypt, caArgon2id, caBLAKE2b,
    caSHA256, caSHA512,
    caSHA3_224, caSHA3_256, caSHA3_384, caSHA3_512,
    caSHAKE128, caSHAKE256);

  {
   * Unified AEAD interface.  Seal returns the ciphertext and writes the
   * authentication tag to Tag.  Open returns True only when the tag
   * verifies; on failure Plain is left empty and no partial plaintext is
   * exposed.
   *}
  ICryptoAead = interface
    ['{6D2C1B4A-7E55-4A11-9E0B-5C2E3D4F5A61}']
    function Seal(const Key, Nonce, AAD, Plain: TBytes; out Tag: TBytes): TBytes;
    function Open(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean;
  end;

  {
   * Default ICryptoAead implementation dispatching on a TCryptoAlgId.
   *}
  TModernAead = class(TInterfacedObject, ICryptoAead)
  private
    FAlg: TCryptoAlgId;
  public
    constructor Create(Alg: TCryptoAlgId);
    property Alg: TCryptoAlgId read FAlg;
    function Seal(const Key, Nonce, AAD, Plain: TBytes; out Tag: TBytes): TBytes;
    function Open(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean;
  end;

  {
   * Static facade for the modern cryptographic suite.
   *}
  TModernCrypto = class sealed
  public const
    {
     * Version string of the modern suite.
     *}
    Version = '2.0.0';

    {
     * Sizes of the fixed-size wire objects (in bytes).
     *}
    MLKEM512_PK_SIZE = 800;
    MLKEM512_SK_SIZE = 1632;
    MLKEM512_CT_SIZE = 768;
    MLKEM768_PK_SIZE = 1184;
    MLKEM768_SK_SIZE = 2400;
    MLKEM768_CT_SIZE = 1088;
    MLKEM1024_PK_SIZE = 1568;
    MLKEM1024_SK_SIZE = 3168;
    MLKEM1024_CT_SIZE = 1568;

    MLDSA44_PK_SIZE = 1312;
    MLDSA44_SK_SIZE = 2560;
    MLDSA44_SIG_SIZE = 2420;
    MLDSA65_PK_SIZE = 1952;
    MLDSA65_SK_SIZE = 4032;
    MLDSA65_SIG_SIZE = 3309;
    MLDSA87_PK_SIZE = 2592;
    MLDSA87_SK_SIZE = 4896;
    MLDSA87_SIG_SIZE = 4627;

    SM2_PK_SIZE = 64;
    SM2_SK_SIZE = 32;
    SM2_SIG_SIZE = 64;
  public
    { ---- Randomness ---- }
    class function SecureRandom(ByteCount: Integer): TBytes; static;

    { ---- Hashes ---- }
    class function SHA256(const Data: TBytes): TBytes; static;
    class function SHA512(const Data: TBytes): TBytes; static;
    class function SHA3_224(const Data: TBytes): TBytes; static;
    class function SHA3_256(const Data: TBytes): TBytes; static;
    class function SHA3_384(const Data: TBytes): TBytes; static;
    class function SHA3_512(const Data: TBytes): TBytes; static;
    class function SHAKE128(const Data: TBytes; OutLen: Integer): TBytes; static;
    class function SHAKE256(const Data: TBytes; OutLen: Integer): TBytes; static;
    class function BLAKE2b(const Data: TBytes; OutLen: Integer; const Key: TBytes): TBytes; static;
    class function SM3(const Data: TBytes): TBytes; static;

    { ---- MAC / KDF ---- }
    class function HMAC_SHA256(const Key, Data: TBytes): TBytes; static;
    class function HMAC_SHA512(const Key, Data: TBytes): TBytes; static;
    class function HKDF_SHA256(const Salt, IKM, Info: TBytes; OutLen: Integer): TBytes; static;
    class function PBKDF2_HMAC_SHA256(const Password, Salt: TBytes; Iterations, OutLen: Integer): TBytes; static;
    class function Scrypt(const Password, Salt: TBytes; N, r, p, OutLen: Integer): TBytes; static;
    class function Argon2id(const Password, Salt: TBytes; TCost, MCostKiB, Parallelism, OutLen: Integer): TBytes; static;

    { ---- AES / AES-GCM / AES-GCM-SIV ---- }
    class function AES_ECB_Encrypt(const Key, Block: TBytes): TBytes; static;
    class function AES_ECB_Decrypt(const Key, Block: TBytes): TBytes; static;
    class function AES_CTR(const Key, CounterBlock, Data: TBytes): TBytes; static;
    class function AES_GCM_Seal(const Key, Nonce, AAD, Plain: TBytes; TagLen: Integer; out Tag: TBytes): TBytes; static;
    class function AES_GCM_Open(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean; static;
    class function AES_GCM_SIV_Seal(const Key, Nonce, AAD, Plain: TBytes; out Tag: TBytes): TBytes; static;
    class function AES_GCM_SIV_Open(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean; static;

    { ---- ChaCha20 / Poly1305 ---- }
    class function ChaCha20_XOR(const Key, Nonce: TBytes; Counter: DWORD; const Data: TBytes): TBytes; static;
    class function Poly1305_MAC(const Key, Data: TBytes): TBytes; static;
    class function ChaCha20_Poly1305_Seal(const Key, Nonce, AAD, Plain: TBytes; out Tag: TBytes): TBytes; static;
    class function ChaCha20_Poly1305_Open(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean; static;

    { ---- Ascon ---- }
    class function Ascon_AEAD128_Seal(const Key, Nonce, AAD, Plain: TBytes; out Tag: TBytes): TBytes; static;
    class function Ascon_AEAD128_Open(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean; static;
    class function Ascon_Hash(const Data: TBytes): TBytes; static;

    { ---- SM4 ---- }
    class function SM4_ECB_Encrypt(const Key, Block: TBytes): TBytes; static;
    class function SM4_ECB_Decrypt(const Key, Block: TBytes): TBytes; static;
    class function SM4_GCM_Seal(const Key, Nonce, AAD, Plain: TBytes; TagLen: Integer; out Tag: TBytes): TBytes; static;
    class function SM4_GCM_Open(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean; static;

    { ---- X25519 / Ed25519 (RFC 7748 / RFC 8032) ---- }
    class function X25519(const Scalar, UCoord: TBytes): TBytes; static;
    class function X25519_Base(const Scalar: TBytes): TBytes; static;
    class function Ed25519_PublicKey(const Seed: TBytes): TBytes; static;
    class function Ed25519_Sign(const Seed, Msg: TBytes): TBytes; static;
    class function Ed25519_Sign_WithNonce(const Seed, Msg, DeterministicNonce: TBytes): TBytes; static;
    class function Ed25519_Verify(const Pub, Msg, Sig: TBytes): Boolean; static;

    { ---- SM2 (GM/T 0003) ---- }
    class function SM2_PublicKeyFromPrivate(const Priv: TBytes): TBytes; static;
    class function SM2_Sign(const Priv, ID, Msg: TBytes): TBytes; static;
    class function SM2_Sign_WithK(const Priv, ID, Msg, K: TBytes): TBytes; static;
    class function SM2_Verify(const Pub, ID, Msg, Sig: TBytes): Boolean; static;
    class function SM2_Encrypt(const Pub, Msg: TBytes): TBytes; static;
    class function SM2_Encrypt_WithK(const Pub, Msg, K: TBytes): TBytes; static;
    class function SM2_Decrypt(const Priv, Cipher: TBytes; out Plain: TBytes): Boolean; static;

    { ---- ML-KEM (FIPS 203) ---- }
    class function MLKEM_KeyGen(Alg: TCryptoAlgId; out PK, SK: TBytes): Boolean; static;
    class function MLKEM_KeyGen_Seed(Alg: TCryptoAlgId; const D, Z: TBytes; out PK, SK: TBytes): Boolean; static;
    class function MLKEM_Encaps(Alg: TCryptoAlgId; const PK: TBytes; out CT, SS: TBytes): Boolean; static;
    class function MLKEM_Encaps_Seed(Alg: TCryptoAlgId; const PK, M: TBytes; out CT, SS: TBytes): Boolean; static;
    class function MLKEM_Decaps(Alg: TCryptoAlgId; const SK, CT: TBytes; out SS: TBytes): Boolean; static;

    { ---- ML-DSA (FIPS 204) ---- }
    class function MLDSA_KeyGen(Alg: TCryptoAlgId; out PK, SK: TBytes): Boolean; static;
    class function MLDSA_KeyGen_Seed(Alg: TCryptoAlgId; const Seed: TBytes; out PK, SK: TBytes): Boolean; static;
    class function MLDSA_Sign(Alg: TCryptoAlgId; const SK, Msg: TBytes; out Sig: TBytes): Boolean; static;
    class function MLDSA_Sign_Deterministic(Alg: TCryptoAlgId; const SK, Msg: TBytes; out Sig: TBytes): Boolean; static;
    class function MLDSA_Sign_Internal(Alg: TCryptoAlgId; const SK, Msg, Rnd: TBytes; out Sig: TBytes): Boolean; static;
    class function MLDSA_Verify(Alg: TCryptoAlgId; const PK, Msg, Sig: TBytes): Boolean; static;

    { ---- SLH-DSA (FIPS 205) ---- }
    class function SLHDSA_KeyGen(Alg: TCryptoAlgId; out PK, SK: TBytes): Boolean; static;
    class function SLHDSA_KeyGen_Seed(Alg: TCryptoAlgId; const SKSeed, SKPrf, PKSeed: TBytes; out PK, SK: TBytes): Boolean; static;
    class function SLHDSA_Sign(Alg: TCryptoAlgId; const SK, Msg: TBytes; out Sig: TBytes): Boolean; static;
    class function SLHDSA_Sign_Seed(Alg: TCryptoAlgId; const SK, Msg, OptRand: TBytes; out Sig: TBytes): Boolean; static;
    class function SLHDSA_Verify(Alg: TCryptoAlgId; const PK, Msg, Sig: TBytes): Boolean; static;

    { ---- AEAD factory ---- }
    class function CreateAead(Alg: TCryptoAlgId): ICryptoAead; static;
  end;