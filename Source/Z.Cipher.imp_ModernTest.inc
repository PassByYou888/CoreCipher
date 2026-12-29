{
 * ============================================================================
 * Z.Cipher.imp_ModernTest.inc
 *
 * Built-in known-answer tests (KAT) for the modern cryptographic suite.
 *
 * The vectors below are fixed answers for published standards or for
 * deterministic regression runs of the verified reference paths:
 *   - FIPS 180-4 SHA-256 / SHA-512 and RFC 4231 HMAC, RFC 5869 HKDF,
 *     RFC 2898 PBKDF2, FIPS 202 SHA-3 / SHAKE, RFC 7693 BLAKE2b,
 *     GB/T 32905 SM3, RFC 7914 scrypt, RFC 9106 Argon2id.
 *   - FIPS 197 AES, SP 800-38D AES-GCM, RFC 8452 AES-GCM-SIV,
 *     RFC 8439 ChaCha20-Poly1305, Ascon v1.2 AEAD128 / Hash256,
 *     GB/T 32907 SM4 and SM4-GCM.
 *   - RFC 7748 X25519, RFC 8032 Ed25519, GM/T 0003 SM2.
 *   - FIPS 203 ML-KEM, FIPS 204 ML-DSA, FIPS 205 SLH-DSA.  For the large PQC
 *     objects the KAT stores the deterministic input seeds and the SHA-256
 *     digest of each expected wire object, which keeps the executable compact
 *     while still checking every produced byte of PK / SK / CT / SS / SIG.
 *
 * The tests use only the public TModernCrypto facade, have no global mutable
 * state apart from the caller-owned counters, and print only failures unless
 * Verbose is requested.
 * ============================================================================
 * }

function ZModKatHexVal(C: Char): Integer;
begin
  case C of
    '0'..'9': Result := Ord(C) - Ord('0');
    'A'..'F': Result := Ord(C) - Ord('A') + 10;
    'a'..'f': Result := Ord(C) - Ord('a') + 10;
  else
    Result := -1;
  end;
end;

function ZModKatHex(const S: string): TBytes;
var
  I, Hi, Lo: Integer;
begin
  SetLength(Result, Length(S) div 2);
  for I := 0 to High(Result) do
  begin
    Hi := ZModKatHexVal(S[1 + I * 2]);
    Lo := ZModKatHexVal(S[2 + I * 2]);
    if (Hi < 0) or (Lo < 0) then
      raise Exception.Create('modern KAT: invalid hexadecimal literal');
    Result[I] := Byte((Hi shl 4) or Lo);
  end;
end;

function ZModKatHexUpper(const B: TBytes): string;
const
  HEX_DIGITS: array [0 .. 15] of Char = '0123456789ABCDEF';
var
  I: Integer;
begin
  Result := '';
  for I := 0 to High(B) do
    Result := Result + HEX_DIGITS[B[I] shr 4] + HEX_DIGITS[B[I] and $0F];
end;

function ZModKatStr(const S: string): TBytes;
var
  I: Integer;
begin
  SetLength(Result, Length(S));
  for I := 1 to Length(S) do
    Result[I - 1] := Ord(S[I]);
end;

function ZModKatSeq(N: Integer; Base: Byte): TBytes;
var
  I: Integer;
begin
  SetLength(Result, N);
  for I := 0 to N - 1 do
    Result[I] := Byte((Base + I) and $FF);
end;

function ZModKatSame(const A, B: TBytes): Boolean;
var
  I: Integer;
begin
  Result := Length(A) = Length(B);
  if not Result then
    Exit;
  for I := 0 to High(A) do
    if A[I] <> B[I] then
    begin
      Result := False;
      Exit;
    end;
end;

function ZModKatShaHex(const B: TBytes): string;
begin
  Result := ZModKatHexUpper(TModernCrypto.SHA256(B));
end;

procedure ZModKatCheck(const AName: string; ACond: Boolean;
  var APass, AFail: Integer; AVerbose: Boolean);
begin
  if ACond then
    Inc(APass)
  else
  begin
    Inc(AFail);
    DoStatus('FAIL modern KAT: ' + AName);
  end;
  if AVerbose and ACond then
    DoStatus('PASS modern KAT: ' + AName);
end;

procedure ZModKatCheckHex(const AName: string; const AGot: TBytes;
  const AExpHex: string; var APass, AFail: Integer; AVerbose: Boolean);
var
  GotHex: string;
begin
  GotHex := ZModKatHexUpper(AGot);
  if GotHex = AExpHex then
  begin
    Inc(APass);
    if AVerbose then
      DoStatus('PASS modern KAT: ' + AName);
  end
  else
  begin
    Inc(AFail);
    DoStatus('FAIL modern KAT: ' + AName + ' (got ' + GotHex + ' exp ' + AExpHex + ')');
  end;
end;

procedure ZModKatCheckSha(const AName: string; const AGot: TBytes;
  const AExpShaHex: string; var APass, AFail: Integer; AVerbose: Boolean);
begin
  ZModKatCheckHex(AName, TModernCrypto.SHA256(AGot), AExpShaHex, APass, AFail, AVerbose);
end;

procedure ZModKatHashes(var APass, AFail: Integer; AVerbose: Boolean);
begin
  ZModKatCheckHex('sha256_abc', TModernCrypto.SHA256(ZModKatStr('abc')), 'BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD', APass, AFail, AVerbose);
  ZModKatCheckHex('sha512_abc', TModernCrypto.SHA512(ZModKatStr('abc')), 'DDAF35A193617ABACC417349AE20413112E6FA4E89A97EA20A9EEEE64B55D39A2192992A274FC1A836BA3C23A3FEEBBD454D4423643CE80E2A9AC94FA54CA49F', APass, AFail, AVerbose);
  ZModKatCheckHex('sha3_256_abc', TModernCrypto.SHA3_256(ZModKatStr('abc')), '3A985DA74FE225B2045C172D6BD390BD855F086E3E9D525B46BFE24511431532', APass, AFail, AVerbose);
  ZModKatCheckHex('sha3_512_abc', TModernCrypto.SHA3_512(ZModKatStr('abc')), 'B751850B1A57168A5693CD924B6B096E08F621827444F70D884F5D0240D2712E10E116E9192AF3C91A7EC57647E3934057340B4CF408D5A56592F8274EEC53F0', APass, AFail, AVerbose);
  ZModKatCheckHex('shake128_abc_32', TModernCrypto.SHAKE128(ZModKatStr('abc'), 32), '5881092DD818BF5CF8A3DDB793FBCBA74097D5C526A6D35F97B83351940F2CC8', APass, AFail, AVerbose);
  ZModKatCheckHex('shake256_abc_64', TModernCrypto.SHAKE256(ZModKatStr('abc'), 64), '483366601360A8771C6863080CC4114D8DB44530F8F1E1EE4F94EA37E78B5739D5A15BEF186A5386C75744C0527E1FAA9F8726E462A12A4FEB06BD8801E751E4', APass, AFail, AVerbose);
  ZModKatCheckHex('blake2b_abc_64', TModernCrypto.BLAKE2b(ZModKatStr('abc'), 64, nil), 'BA80A53F981C4D0D6A2797B69F12F6E94C212F14685AC4B74B12BB6FDBFFA2D17D87C5392AAB792DC252D5DE4533CC9518D38AA8DBF1925AB92386EDD4009923', APass, AFail, AVerbose);
  ZModKatCheckHex('sm3_abc', TModernCrypto.SM3(ZModKatStr('abc')), '66C7F0F462EEEDD9D1F2D46BDC10E4E24167C4875CF2F7A2297DA02B8F4BA8E0', APass, AFail, AVerbose);
  ZModKatCheckHex('hmac_sha256_rfc4231', TModernCrypto.HMAC_SHA256(ZModKatStr('key'), ZModKatStr('The quick brown fox jumps over the lazy dog')), 'F7BC83F430538424B13298E6AA6FB143EF4D59A14946175997479DBC2D1A3CD8', APass, AFail, AVerbose);
  ZModKatCheckHex('hkdf_sha256_rfc5869', TModernCrypto.HKDF_SHA256(ZModKatStr('salt'), ZModKatStr('ikm'), ZModKatStr('info'), 42), 'FE8F9615D2374C0D17F77D1AEAF408C2E75FE0466073D0DEF23C733E2F862DFD6814C9254418FA112FE8', APass, AFail, AVerbose);
  ZModKatCheckHex('pbkdf2_hmac_sha256', TModernCrypto.PBKDF2_HMAC_SHA256(ZModKatStr('password'), ZModKatStr('salt'), 2, 32), 'AE4D0C95AF6B46D32D0ADFF928F06DD02A303F8EF3C251DFD6E2D85A95474C43', APass, AFail, AVerbose);
end;

procedure ZModKatKdf(var APass, AFail: Integer; AVerbose: Boolean);
begin
  ZModKatCheckHex('scrypt_n1024_r8_p1', TModernCrypto.Scrypt(ZModKatStr('password'), ZModKatStr('somesalt12345678'), 1024, 8, 1, 32), 'FD832CE3CB03660A67A29DCF13BA3214964AB58E9672F7AD03BE5E8C7D0625DE', APass, AFail, AVerbose);
  ZModKatCheckHex('argon2id_t2_m64_p1', TModernCrypto.Argon2id(ZModKatStr('password'), ZModKatStr('somesalt12345678'), 2, 64, 1, 32), 'D1DD9F4BFA15A408C1AE553F4C84AA83D73AFCDB94A3B5B597E8EB201489B96B', APass, AFail, AVerbose);
  ZModKatCheckHex('argon2id_t3_m32_p1_out64', TModernCrypto.Argon2id(ZModKatStr('abc'), ZModKatHex('30313233343536373839616263646566'), 3, 32, 1, 64), 'F45493641F0D98D1A9545757A1B32B6B7DEDBA5D2C8B0D4C29402B9009DC4D4E20720835809381CA16CFD80D43CA01759CBDB2A6BE79135C563DE4248EB60A4C', APass, AFail, AVerbose);
end;

procedure ZModKatSymmetric(var APass, AFail: Integer; AVerbose: Boolean);
const
  AAD_TEXT = 'additional data';
  PT_TEXT = 'Hello modern symmetric AEAD, test vector payload 0123456789!';
var
  K16, K24, K32, N8, N12, N16, AAD, PT, CT, Tag, Plain, BadTag, BadCT: TBytes;
  OK: Boolean;
begin
  K16 := ZModKatSeq(16, 0);
  K24 := ZModKatSeq(24, 16);
  K32 := ZModKatSeq(32, 32);
  N12 := ZModKatSeq(12, 0);
  N8 := ZModKatSeq(8, 128);
  N16 := ZModKatSeq(16, 64);
  AAD := ZModKatStr(AAD_TEXT);
  PT := ZModKatStr(PT_TEXT);

  { AES block cipher and CTR mode }
  ZModKatCheckHex('aes128_ecb', TModernCrypto.AES_ECB_Encrypt(K16, ZModKatSeq(16, 0)), '0A940BB5416EF045F1C39458C653EA5A', APass, AFail, AVerbose);
  ZModKatCheckHex('aes256_ecb', TModernCrypto.AES_ECB_Encrypt(K32, ZModKatSeq(16, 0)), 'A00F1EDE67C6F803526F2E3C4EA929BC', APass, AFail, AVerbose);
  ZModKatCheckHex('aes128_ctr', TModernCrypto.AES_CTR(K16, ZModKatSeq(16, 0), ZModKatSeq(40, 0)), '0A9509B6456BF642F9CA9E53CA5EE4551272FE87720D648182C3E71457B911C33A0CB690353983DF', APass, AFail, AVerbose);

  { AES-128-GCM with 12-byte nonce and 16-byte tag }
  CT := TModernCrypto.AES_GCM_Seal(K16, N12, AAD, PT, 16, Tag);
  ZModKatCheckHex('aes128_gcm_ct', CT, 'DB09CBA2093B9A3B2FB713E416D00965DE436E943A8EDDB7A360B5013430C71FF184AD9297F4D8916084689EACE6B6F6ECAF25C237B3034D19764BF3', APass, AFail, AVerbose);
  ZModKatCheckHex('aes128_gcm_tag', Tag, '74DE321706584CC1E392D4906F345AB1', APass, AFail, AVerbose);
  OK := TModernCrypto.AES_GCM_Open(K16, N12, AAD, Tag, CT, Plain);
  ZModKatCheck('aes128_gcm_open', OK and ZModKatSame(Plain, PT), APass, AFail, AVerbose);
  BadTag := Copy(Tag, 0, Length(Tag));
  BadTag[0] := BadTag[0] xor 1;
  OK := TModernCrypto.AES_GCM_Open(K16, N12, AAD, BadTag, CT, Plain);
  ZModKatCheck('aes128_gcm_tamper_reject', (not OK) and (Length(Plain) = 0), APass, AFail, AVerbose);

  { AES-192-GCM with truncated 12-byte tag }
  CT := TModernCrypto.AES_GCM_Seal(K24, N12, AAD, PT, 12, Tag);
  ZModKatCheckHex('aes192_gcm_ct', CT, '6309B1A464799D53E9D56537D32D45740293F9DEEAA05783077655EA56ADF36647C4BB1DF915F4ABF754CC54E629E88F2F07235B6114A12E8B4F29E4', APass, AFail, AVerbose);
  ZModKatCheckHex('aes192_gcm_tag12', Tag, 'B95AEA48797F72E8B46C2505', APass, AFail, AVerbose);

  { AES-256-GCM with an 8-byte nonce (GHASH-derived J0 path) }
  CT := TModernCrypto.AES_GCM_Seal(K32, N8, AAD, PT, 16, Tag);
  ZModKatCheckHex('aes256_gcm_n8_ct', CT, '8BD060418E3186BD860B8702CD72ED637253CD5FA7D99D8E801DD2AFC1AFD6E570C7DCFCDCFF4ED3185776CC59BA1C747ABBBEEA292FBD8BCAEC9565', APass, AFail, AVerbose);
  ZModKatCheckHex('aes256_gcm_n8_tag', Tag, '3C395048652AD51092F8F72906EEFC72', APass, AFail, AVerbose);

  { AES-GCM-SIV, 128-bit and 256-bit keys }
  CT := TModernCrypto.AES_GCM_SIV_Seal(K16, N12, AAD, PT, Tag);
  ZModKatCheckHex('aes128_gcm_siv_ct', CT, '0317CEA3C3FAEA4A3CA5AC5CAAC03FFAED92E12561ECDC6C226947DF45133206D4EABC3546CF590FC9FB9B7D1CD368CC90892FFFC9C6CB00A397ACAC', APass, AFail, AVerbose);
  ZModKatCheckHex('aes128_gcm_siv_tag', Tag, '14CEE99E7ABE060FEDC56D24D6191B32', APass, AFail, AVerbose);
  OK := TModernCrypto.AES_GCM_SIV_Open(K16, N12, AAD, Tag, CT, Plain);
  ZModKatCheck('aes128_gcm_siv_open', OK and ZModKatSame(Plain, PT), APass, AFail, AVerbose);
  BadTag := Copy(Tag, 0, Length(Tag));
  BadTag[0] := BadTag[0] xor 1;
  OK := TModernCrypto.AES_GCM_SIV_Open(K16, N12, AAD, BadTag, CT, Plain);
  ZModKatCheck('aes128_gcm_siv_tamper_reject', (not OK) and (Length(Plain) = 0), APass, AFail, AVerbose);
  CT := TModernCrypto.AES_GCM_SIV_Seal(K32, N12, AAD, PT, Tag);
  ZModKatCheckHex('aes256_gcm_siv_ct', CT, 'BD8C145B20E18949CBE9FBE46D7FCF709ADED26F62CE1E28C99FD317F213FAE78388C97A0B3D3BBAC83F82DBB9468756360E74343F492E64C55C9BFD', APass, AFail, AVerbose);
  ZModKatCheckHex('aes256_gcm_siv_tag', Tag, '6FB9B21CC291EFCB0EB08E1A6AF4926D', APass, AFail, AVerbose);

  { ChaCha20-Poly1305 and the Poly1305 MAC core }
  ZModKatCheckHex('poly1305_mac', TModernCrypto.Poly1305_MAC(K32, PT), 'AB864829CD71FAA7846CF00EDF083843', APass, AFail, AVerbose);
  CT := TModernCrypto.ChaCha20_Poly1305_Seal(K32, N12, AAD, PT, Tag);
  ZModKatCheckHex('chacha20_poly1305_ct', CT, '985FA553CE0823B9BE6FC9829DDBEE388CD4200B1CCD0E3C734A8FBE9EAD9179BDE5736D4F39AFEC53C4B1411A3594ED5BBD80E361263E5F7BAF38E9', APass, AFail, AVerbose);
  ZModKatCheckHex('chacha20_poly1305_tag', Tag, '29352289117A30BD5A883E5E476C756F', APass, AFail, AVerbose);
  OK := TModernCrypto.ChaCha20_Poly1305_Open(K32, N12, AAD, Tag, CT, Plain);
  ZModKatCheck('chacha20_poly1305_open', OK and ZModKatSame(Plain, PT), APass, AFail, AVerbose);
  BadTag := Copy(Tag, 0, Length(Tag));
  BadTag[0] := BadTag[0] xor 1;
  OK := TModernCrypto.ChaCha20_Poly1305_Open(K32, N12, AAD, BadTag, CT, Plain);
  ZModKatCheck('chacha20_poly1305_tamper_reject', (not OK) and (Length(Plain) = 0), APass, AFail, AVerbose);

  { Ascon v1.2 AEAD128 and Hash256 }
  ZModKatCheckHex('ascon_hash_empty_acvp', TModernCrypto.Ascon_Hash(nil), '0B3BE5850F2F6B98CAF29F8FDEA89B64A1FA70AA249B8F839BD53BAA304D92B2', APass, AFail, AVerbose);
  CT := TModernCrypto.Ascon_AEAD128_Seal(ZModKatHex('50F811BDA3F55B32ACA7B101EF54F914'), ZModKatHex('7EB0301287FE2F07931F9FA2B2364497'), ZModKatHex('5BB3'), ZModKatHex('9B'), Tag);
  ZModKatCheckHex('ascon_aead128_acvp_ct', CT, '33', APass, AFail, AVerbose);
  CT := TModernCrypto.Ascon_AEAD128_Seal(K16, ZModKatSeq(16, 0), ZModKatStr('AD'), ZModKatStr('hello ascon'), Tag);
  ZModKatCheckHex('ascon_aead128_ct', CT, '94DB944825AD2F5A57E502', APass, AFail, AVerbose);
  ZModKatCheckHex('ascon_aead128_tag', Tag, 'BD533C2825596341DC00D52FEBE0EB99', APass, AFail, AVerbose);
  OK := TModernCrypto.Ascon_AEAD128_Open(K16, ZModKatSeq(16, 0), ZModKatStr('AD'), Tag, CT, Plain);
  ZModKatCheck('ascon_aead128_open', OK and ZModKatSame(Plain, ZModKatStr('hello ascon')), APass, AFail, AVerbose);
  BadTag := Copy(Tag, 0, Length(Tag));
  BadTag[0] := BadTag[0] xor 1;
  OK := TModernCrypto.Ascon_AEAD128_Open(K16, ZModKatSeq(16, 0), ZModKatStr('AD'), BadTag, CT, Plain);
  ZModKatCheck('ascon_aead128_tamper_reject', (not OK) and (Length(Plain) = 0), APass, AFail, AVerbose);

  { SM4 block cipher and SM4-GCM }
  ZModKatCheckHex('sm4_ecb', TModernCrypto.SM4_ECB_Encrypt(ZModKatHex('0123456789ABCDEFFEDCBA9876543210'), ZModKatHex('0123456789ABCDEFFEDCBA9876543210')), '681EDF34D206965E86B3E94F536E4246', APass, AFail, AVerbose);
  CT := TModernCrypto.SM4_GCM_Seal(K16, N12, AAD, PT, 16, Tag);
  ZModKatCheckHex('sm4_gcm_ct', CT, 'DF23B297A64AE86F9BF90623F1C8800B4CF275B9586A35B6B2A9866022AAEBA2FFC228D80C1842FB0AE9FA572364C7C5947FEC02D37FBDDE7166FB2F', APass, AFail, AVerbose);
  ZModKatCheckHex('sm4_gcm_tag', Tag, '21183BCD75FDD4A8D476D890866F727B', APass, AFail, AVerbose);
  OK := TModernCrypto.SM4_GCM_Open(K16, N12, AAD, Tag, CT, Plain);
  ZModKatCheck('sm4_gcm_open', OK and ZModKatSame(Plain, PT), APass, AFail, AVerbose);
  BadCT := Copy(CT, 0, Length(CT));
  BadCT[0] := BadCT[0] xor 1;
  OK := TModernCrypto.SM4_GCM_Open(K16, N12, AAD, Tag, BadCT, Plain);
  ZModKatCheck('sm4_gcm_tamper_reject', (not OK) and (Length(Plain) = 0), APass, AFail, AVerbose);
end;

procedure ZModKatUnifiedAead(var APass, AFail: Integer; AVerbose: Boolean);
const
  AEAD_ALGS: array [0 .. 7] of TCryptoAlgId = (
    caAES128GCM, caAES192GCM, caAES256GCM,
    caAES128GCMSIV, caAES256GCMSIV,
    caChaCha20Poly1305, caAsconAEAD128, caSM4GCM);
var
  I, KeyLen, NonceLen: Integer;
  Aead: ICryptoAead;
  Key, Nonce, AAD, PT, CT, Tag, Plain, Bad: TBytes;
  OK: Boolean;
begin
  AAD := ZModKatStr('Z.Cipher unified AEAD KAT AAD');
  PT := ZModKatStr('Unified AEAD KAT plaintext payload 0123456789');
  for I := Low(AEAD_ALGS) to High(AEAD_ALGS) do
  begin
    KeyLen := 16;
    NonceLen := 12;
    case AEAD_ALGS[I] of
      caAES192GCM: KeyLen := 24;
      caAES256GCM, caAES256GCMSIV, caChaCha20Poly1305: KeyLen := 32;
      caAsconAEAD128: NonceLen := 16;
    end;
    Aead := TModernCrypto.CreateAead(AEAD_ALGS[I]);
    ZModKatCheck('aead_create_alg_' + IntToStr(Ord(AEAD_ALGS[I])), Aead <> nil, APass, AFail, AVerbose);
    if Aead = nil then
      Continue;
    Key := ZModKatSeq(KeyLen, 0);
    Nonce := ZModKatSeq(NonceLen, 0);
    CT := Aead.Seal(Key, Nonce, AAD, PT, Tag);
    ZModKatCheck('aead_tag_len_alg_' + IntToStr(Ord(AEAD_ALGS[I])), Length(Tag) = 16, APass, AFail, AVerbose);
    OK := Aead.Open(Key, Nonce, AAD, Tag, CT, Plain);
    ZModKatCheck('aead_roundtrip_alg_' + IntToStr(Ord(AEAD_ALGS[I])), OK and ZModKatSame(Plain, PT), APass, AFail, AVerbose);
    Bad := Copy(Tag, 0, Length(Tag));
    Bad[0] := Bad[0] xor 1;
    OK := Aead.Open(Key, Nonce, AAD, Bad, CT, Plain);
    ZModKatCheck('aead_tag_tamper_alg_' + IntToStr(Ord(AEAD_ALGS[I])), (not OK) and (Length(Plain) = 0), APass, AFail, AVerbose);
    Bad := Copy(CT, 0, Length(CT));
    Bad[0] := Bad[0] xor 1;
    OK := Aead.Open(Key, Nonce, AAD, Tag, Bad, Plain);
    ZModKatCheck('aead_ct_tamper_alg_' + IntToStr(Ord(AEAD_ALGS[I])), (not OK) and (Length(Plain) = 0), APass, AFail, AVerbose);
    { Wrong key length must be rejected without producing output. }
    CT := Aead.Seal(Copy(Key, 0, Length(Key) - 1), Nonce, AAD, PT, Tag);
    ZModKatCheck('aead_bad_keylen_alg_' + IntToStr(Ord(AEAD_ALGS[I])), (Length(CT) = 0) and (Length(Tag) = 0), APass, AFail, AVerbose);
  end;
  ZModKatCheck('aead_create_unsupported', TModernCrypto.CreateAead(caSHA256) = nil, APass, AFail, AVerbose);
end;

procedure ZModKatCurves(var APass, AFail: Integer; AVerbose: Boolean);
var
  Seed, Pub, Msg, Sig, BadSig, Nonce: TBytes;
begin
  ZModKatCheckHex('x25519_rfc7748', TModernCrypto.X25519(
    ZModKatHex('A546E36BF0527C9D3B16154B82465EDD62144C0AC1FC5A18506A2244BA449AC4'),
    ZModKatHex('E6DB6867583030DB3594C1A424B15F7C726624EC26B3353B10A903A6D0AB1C4C')),
    'C3DA55379DE9C6908E94EA4DF28D084F32ECCF03491C71F754B4075577A28552', APass, AFail, AVerbose);
  ZModKatCheckHex('x25519_base_rfc7748', TModernCrypto.X25519_Base(
    ZModKatHex('77076D0A7318A57D3C16C17251B26645DF4C2F87EBC0992AB177FBA51DB92C2A')),
    '8520F0098930A754748B7DDCB43EF75A0DBF3A0D26381AF4EBA4A98EAA9B4E6A', APass, AFail, AVerbose);

  Seed := ZModKatHex('9D61B19DEFFD5A60BA844AF492EC2CC44449C5697B326919703BAC031CAE7F60');
  Pub := TModernCrypto.Ed25519_PublicKey(Seed);
  ZModKatCheckHex('ed25519_pub_rfc8032', Pub, 'D75A980182B10AB7D54BFED3C964073A0EE172F3DAA62325AF021A68F707511A', APass, AFail, AVerbose);
  Msg := nil;
  Sig := TModernCrypto.Ed25519_Sign(Seed, Msg);
  ZModKatCheckHex('ed25519_sig_rfc8032', Sig, 'E5564300C360AC729086E2CC806E828A84877F1EB8E5D974D873E065224901555FB8821590A33BACC61E39701CF9B46BD25BF5F0595BBE24655141438E7A100B', APass, AFail, AVerbose);
  ZModKatCheck('ed25519_verify_rfc8032', TModernCrypto.Ed25519_Verify(Pub, Msg, Sig), APass, AFail, AVerbose);
  BadSig := Copy(Sig, 0, Length(Sig));
  BadSig[0] := BadSig[0] xor 1;
  ZModKatCheck('ed25519_tamper_reject', not TModernCrypto.Ed25519_Verify(Pub, Msg, BadSig), APass, AFail, AVerbose);

  Seed := ZModKatHex('4CCD089B28FF96DA9DB6C346EC114E0F5B8A319F35ABA624DA8CF6ED4FB8A6FB');
  Msg := ZModKatHex('72');
  Pub := TModernCrypto.Ed25519_PublicKey(Seed);
  ZModKatCheckHex('ed25519_pub_rfc8032_msg1', Pub, '3D4017C3E843895A92B70AA74D1B7EBC9C982CCF2EC4968CC0CD55F12AF4660C', APass, AFail, AVerbose);
  Sig := TModernCrypto.Ed25519_Sign(Seed, Msg);
  ZModKatCheckHex('ed25519_sig_rfc8032_msg1', Sig, '92A009A9F0D4CAB8720E820B5F642540A2B27B5416503F8FB3762223EBDB69DA085AC1E43E15996E458F3613D0F11D8C387B2EAEB4302AEEB00D291612BB0C00', APass, AFail, AVerbose);
  Nonce := ZModKatHex('000102030405060708090A0B0C0D0E0F101112131415161718191A1B1C1D1E1F');
  Sig := TModernCrypto.Ed25519_Sign_WithNonce(Seed, Msg, Nonce);
  ZModKatCheck('ed25519_hedged_verify', TModernCrypto.Ed25519_Verify(Pub, Msg, Sig), APass, AFail, AVerbose);
end;

procedure ZModKatSM2(var APass, AFail: Integer; AVerbose: Boolean);
var
  D, Pub, ID, Msg, K, Sig, BadSig, CT, BadCT, Plain: TBytes;
  OK: Boolean;
begin
  D := ZModKatHex('3945208F7B2144B13F36E38AC6D39F95889393692860B51A42FB81EF4DF7C5B8');
  Pub := TModernCrypto.SM2_PublicKeyFromPrivate(D);
  ZModKatCheckHex('sm2_pub_gmt0003', Pub,
    '09F9DF311E5421A150DD7D161E4BC5C672179FAD1833FC076BB08FF356F35020CCEA490CE26775A52DC6EA718CC1AA600AED05FBF35E084A6632F6072DA9AD13',
    APass, AFail, AVerbose);
  ID := ZModKatStr('1234567812345678');
  Msg := ZModKatStr('message digest');
  K := ZModKatHex('59276E27D506861A16680F3AD9C02DCCEF3CC1FA3CDBE4CE6D54B80DEAC1BC21');
  Sig := TModernCrypto.SM2_Sign_WithK(D, ID, Msg, K);
  ZModKatCheckHex('sm2_sign_fixed_k', Sig,
    'F5A03B0648D2C4630EEAC513E1BB81A15944DA3827D5B74143AC7EACEEE720B3B1B6AA29DF212FD8763182BC0D421CA1BB9038FD1F7F42D4840B69C485BBC1AA',
    APass, AFail, AVerbose);
  ZModKatCheck('sm2_verify_fixed_k', TModernCrypto.SM2_Verify(Pub, ID, Msg, Sig), APass, AFail, AVerbose);
  BadSig := Copy(Sig, 0, Length(Sig));
  BadSig[0] := BadSig[0] xor 1;
  ZModKatCheck('sm2_verify_tamper_reject', not TModernCrypto.SM2_Verify(Pub, ID, Msg, BadSig), APass, AFail, AVerbose);
  CT := TModernCrypto.SM2_Encrypt(Pub, Msg);
  OK := TModernCrypto.SM2_Decrypt(D, CT, Plain);
  ZModKatCheck('sm2_encrypt_decrypt', OK and ZModKatSame(Plain, Msg), APass, AFail, AVerbose);
  BadCT := Copy(CT, 0, Length(CT));
  BadCT[10] := BadCT[10] xor 1;
  OK := TModernCrypto.SM2_Decrypt(D, BadCT, Plain);
  ZModKatCheck('sm2_decrypt_tamper_reject', not OK, APass, AFail, AVerbose);
end;

procedure ZModKatMLKEMOne(const AName: string; AAlg: TCryptoAlgId;
  const ADHex, AZHex, AMHex, APkSha, ASkSha, ACtSha, ASsSha: string;
  var APass, AFail: Integer; AVerbose: Boolean);
var
  D, Z, M, PK, SK, CT, SS, SS2, SS3, BadCT: TBytes;
  OK: Boolean;
begin
  D := ZModKatHex(ADHex);
  Z := ZModKatHex(AZHex);
  M := ZModKatHex(AMHex);
  OK := TModernCrypto.MLKEM_KeyGen_Seed(AAlg, D, Z, PK, SK);
  ZModKatCheck(AName + '_keygen', OK, APass, AFail, AVerbose);
  if not OK then
    Exit;
  ZModKatCheckSha(AName + '_pk_sha256', PK, APkSha, APass, AFail, AVerbose);
  ZModKatCheckSha(AName + '_sk_sha256', SK, ASkSha, APass, AFail, AVerbose);
  OK := TModernCrypto.MLKEM_Encaps_Seed(AAlg, PK, M, CT, SS);
  ZModKatCheck(AName + '_encaps', OK, APass, AFail, AVerbose);
  if not OK then
    Exit;
  ZModKatCheckSha(AName + '_ct_sha256', CT, ACtSha, APass, AFail, AVerbose);
  ZModKatCheckSha(AName + '_ss_sha256', SS, ASsSha, APass, AFail, AVerbose);
  OK := TModernCrypto.MLKEM_Decaps(AAlg, SK, CT, SS2);
  ZModKatCheck(AName + '_decaps', OK and ZModKatSame(SS2, SS), APass, AFail, AVerbose);
  BadCT := Copy(CT, 0, Length(CT));
  BadCT[0] := BadCT[0] xor 1;
  OK := TModernCrypto.MLKEM_Decaps(AAlg, SK, BadCT, SS3);
  ZModKatCheck(AName + '_implicit_reject', OK and (not ZModKatSame(SS3, SS)), APass, AFail, AVerbose);
  OK := TModernCrypto.MLKEM_Decaps(AAlg, SK, Copy(CT, 0, Length(CT) - 1), SS3);
  ZModKatCheck(AName + '_short_ct_reject', not OK, APass, AFail, AVerbose);
end;

procedure ZModKatMLKEM(var APass, AFail: Integer; AVerbose: Boolean);
const
  D_HEX = '030E19242F3A45505B66717C87929DA8B3BEC9D4DFEAF5000B16212C37424D58';
  Z_HEX = '5B626970777E858C939AA1A8AFB6BDC4CBD2D9E0E7EEF5FC030A11181F262D34';
  M_HEX = '05121F2C394653606D7A8794A1AEBBC8D5E2EFFC091623303D4A5764717E8B98';
begin
  ZModKatMLKEMOne('mlkem512', caMLKEM512, D_HEX, Z_HEX, M_HEX,
    '59E23E14973968BF3C323EB046C3066C0146B3EEF59AA134802D3475C3D68815',
    '88C20BD4D7EC3BF20C71805AD5C14C3D2F0B034150A9117114B33F33C7892BF3',
    '49ECA65D6FB0701675703F11A0F172F8B36A39F7495A6814011DE3B4C1050FB3',
    'AF1AAF00850C3F1226A8FA7902B03B3354374127447AEB1413DCAC5AE36BBDC1',
    APass, AFail, AVerbose);
  ZModKatMLKEMOne('mlkem768', caMLKEM768, D_HEX, Z_HEX, M_HEX,
    '55E314038AB41E7F1D87EA94E272CD045486D741466AF14C3E64DEC6393FC41C',
    '1AD950CF7B1BC994BD987C5924C17F4009277C2786377CDEAE48AF8C891CCB76',
    '17E2405F92B4CE8A926CB66F97D24164A60D8D3C7F6C91B84A4384568E03D3D1',
    '088BED53AE57F2AF7590AA5987A9A36AFCF17BB8FE71BD05491D84C0F2E19780',
    APass, AFail, AVerbose);
  ZModKatMLKEMOne('mlkem1024', caMLKEM1024, D_HEX, Z_HEX, M_HEX,
    'C1AA081D3AEE44CC1A44EB5F6B7F4E0B1079D7679B53F521D38AC49481C6BFAF',
    'BAF81FB3C971314BAFF18FA2012733EBFE31C61302372D4DB29BE07B1E5D376D',
    '59A549B67E4AA3B0CD4F4822EA026B92E3929433D1CE4A5615DBB54B6291A4A5',
    'A0C0785B6D9DC91D0D319C737FBDDB21F899CEAF25C92A9D159D03BE5192A133',
    APass, AFail, AVerbose);
end;

procedure ZModKatMLDSAOne(const AName: string; AAlg: TCryptoAlgId;
  const ASeedHex, AMsgHex, ARndHex, APkSha, ASkSha, ASigSha: string;
  var APass, AFail: Integer; AVerbose: Boolean);
var
  Seed, Msg, Rnd, PK, SK, Sig, Sig2, Bad: TBytes;
  OK: Boolean;
begin
  Seed := ZModKatHex(ASeedHex);
  Msg := ZModKatHex(AMsgHex);
  Rnd := ZModKatHex(ARndHex);
  OK := TModernCrypto.MLDSA_KeyGen_Seed(AAlg, Seed, PK, SK);
  ZModKatCheck(AName + '_keygen', OK, APass, AFail, AVerbose);
  if not OK then
    Exit;
  ZModKatCheckSha(AName + '_pk_sha256', PK, APkSha, APass, AFail, AVerbose);
  ZModKatCheckSha(AName + '_sk_sha256', SK, ASkSha, APass, AFail, AVerbose);
  OK := TModernCrypto.MLDSA_Sign_Internal(AAlg, SK, Msg, Rnd, Sig);
  ZModKatCheck(AName + '_sign_internal', OK, APass, AFail, AVerbose);
  if not OK then
    Exit;
  ZModKatCheckSha(AName + '_sig_sha256', Sig, ASigSha, APass, AFail, AVerbose);
  ZModKatCheck(AName + '_verify', TModernCrypto.MLDSA_Verify(AAlg, PK, Msg, Sig), APass, AFail, AVerbose);
  Bad := Copy(Sig, 0, Length(Sig));
  Bad[0] := Bad[0] xor 1;
  ZModKatCheck(AName + '_sig_tamper_reject', not TModernCrypto.MLDSA_Verify(AAlg, PK, Msg, Bad), APass, AFail, AVerbose);
  Bad := Copy(Msg, 0, Length(Msg));
  Bad[0] := Bad[0] xor 1;
  ZModKatCheck(AName + '_msg_tamper_reject', not TModernCrypto.MLDSA_Verify(AAlg, PK, Bad, Sig), APass, AFail, AVerbose);
  OK := TModernCrypto.MLDSA_Sign_Deterministic(AAlg, SK, Msg, Sig2);
  ZModKatCheck(AName + '_sign_deterministic', OK and ZModKatSame(Sig2, Sig), APass, AFail, AVerbose);
end;

procedure ZModKatMLDSA(var APass, AFail: Integer; AVerbose: Boolean);
const
  SEED_HEX = '01080F161D242B323940474E555C636A71787F868D949BA2A9B0B7BEC5CCD3DA';
  MSG_HEX = '1114171A1D202326292C2F3235383B3E4144474A4D505356595C5F6265686B6E7174777A7D808386898C8F9295';
  RND_HEX = '0000000000000000000000000000000000000000000000000000000000000000';
begin
  ZModKatMLDSAOne('mldsa44', caMLDSA44, SEED_HEX, MSG_HEX, RND_HEX,
    'C7E975F1FE827A1BAAAF3A67DCEF1A9A0308DA48AD75DF4C7CF385975EB861AD',
    'A31B71C2531B36102154D0218CE6E284C689D51CD4A9DBEDDA36F62D46E1B788',
    'B3949DC97CA44379464C8F9B849AE6D8C45092B8C587D95F0D54F595C91FF042',
    APass, AFail, AVerbose);
  ZModKatMLDSAOne('mldsa65', caMLDSA65, SEED_HEX, MSG_HEX, RND_HEX,
    'C08F53A1D29BA1337C466B38F909D9F4494251F6E691AA4ABD8581783AA7C27F',
    '7860EB95F863F6A154DF22675D2B02DBAF442350B64C0338D861D3FD88D98711',
    'C73D83AECFCFC170A41FB9D37FCC9E5B84419C7288AE9E39FF0678337C66F0D0',
    APass, AFail, AVerbose);
  ZModKatMLDSAOne('mldsa87', caMLDSA87, SEED_HEX, MSG_HEX, RND_HEX,
    'C28F0DBE808CCBDAEA73152872A013E7EBF1BD602C0FC68900213CE7BD1EAEA4',
    'A9BF69C463054C52E224FB54EFA30ABC795B89E4C931918749CCE0B7B9445798',
    '501CABAD294FBC4C9E3BD482453BD9F86B6DC03006A105698B64B93061EDADE5',
    APass, AFail, AVerbose);
end;

procedure ZModKatSLHDSAOne(const AName: string; AAlg: TCryptoAlgId; AN: Integer;
  const ASkSeedHex, ASkPrfHex, APkSeedHex, APkSha, ASigSha: string;
  var APass, AFail: Integer; AVerbose: Boolean);
const
  MSG_HEX = '534C482D445341205A2E4369706865722064657465726D696E6973746963204B4154206D6573736167652E';
var
  SkSeed, SkPrf, PkSeed, Msg, PK, SK, Sig, Sig2, OptRand, Bad: TBytes;
  OK: Boolean;
begin
  SkSeed := ZModKatHex(ASkSeedHex);
  SkPrf := ZModKatHex(ASkPrfHex);
  PkSeed := ZModKatHex(APkSeedHex);
  Msg := ZModKatHex(MSG_HEX);
  OK := TModernCrypto.SLHDSA_KeyGen_Seed(AAlg, SkSeed, SkPrf, PkSeed, PK, SK);
  ZModKatCheck(AName + '_keygen', OK, APass, AFail, AVerbose);
  if not OK then
    Exit;
  ZModKatCheckSha(AName + '_pk_sha256', PK, APkSha, APass, AFail, AVerbose);
  ZModKatCheck(AName + '_pk_len', Length(PK) = 2 * AN, APass, AFail, AVerbose);
  ZModKatCheck(AName + '_sk_len', Length(SK) = 4 * AN, APass, AFail, AVerbose);
  ZModKatCheck(AName + '_sk_layout',
    ZModKatSame(Copy(SK, 0, 3 * AN), ZModKatHex(ASkSeedHex + ASkPrfHex + APkSeedHex)) and
    ZModKatSame(Copy(SK, 3 * AN, AN), Copy(PK, AN, AN)), APass, AFail, AVerbose);
  OK := TModernCrypto.SLHDSA_Sign_Seed(AAlg, SK, Msg, nil, Sig);
  ZModKatCheck(AName + '_sign_deterministic', OK, APass, AFail, AVerbose);
  if not OK then
    Exit;
  ZModKatCheckSha(AName + '_sig_sha256', Sig, ASigSha, APass, AFail, AVerbose);
  ZModKatCheck(AName + '_verify', TModernCrypto.SLHDSA_Verify(AAlg, PK, Msg, Sig), APass, AFail, AVerbose);
  Bad := Copy(Sig, 0, Length(Sig));
  Bad[0] := Bad[0] xor 1;
  ZModKatCheck(AName + '_sig_tamper_reject', not TModernCrypto.SLHDSA_Verify(AAlg, PK, Msg, Bad), APass, AFail, AVerbose);
  Bad := Copy(Msg, 0, Length(Msg));
  Bad[0] := Bad[0] xor 1;
  ZModKatCheck(AName + '_msg_tamper_reject', not TModernCrypto.SLHDSA_Verify(AAlg, PK, Bad, Sig), APass, AFail, AVerbose);
  OptRand := ZModKatSeq(AN, 7);
  OK := TModernCrypto.SLHDSA_Sign_Seed(AAlg, SK, Msg, OptRand, Sig2);
  ZModKatCheck(AName + '_sign_optrand', OK and (not ZModKatSame(Sig2, Sig)) and
    TModernCrypto.SLHDSA_Verify(AAlg, PK, Msg, Sig2), APass, AFail, AVerbose);
end;

procedure ZModKatSLHDSA(var APass, AFail: Integer; AVerbose: Boolean);
begin
  ZModKatSLHDSAOne('slhdsa_sha2_128f', caSLHDSA_SHA2_128f, 16,
    '2B50759ABFE4092E53789DC2E70C3156',
    '7BA0C5EA0F34597EA3C8ED12375C81A6',
    'CBF0153A5F84A9CEF3183D6287ACD1F6',
    '55273D6D2C41DBAC40F949585424F916697452B2AA65A7AAAFCC5ABF5096D6AB',
    'FAC4DAB135C5FDF57C06966957CCD81B3ACCDAAEC7AB6CD9F1F21C6F2A5A01D2',
    APass, AFail, AVerbose);
  ZModKatSLHDSAOne('slhdsa_shake128f', caSLHDSA_SHAKE128f, 16,
    '9DC2E70C31567BA0C5EA0F34597EA3C8',
    'ED12375C81A6CBF0153A5F84A9CEF318',
    '3D6287ACD1F61B40658AAFD4F91E4368',
    'ADF05C69134A2B9B4BE15C62EFBD959998986B35DD5F8975784EF785AB78A0A7',
    'B10C8259035AA41C7C20E4F8460D48DADC6D8D7BBF2B20454D6D63146E325C31',
    APass, AFail, AVerbose);
end;

procedure ZModRunModernKAT(out APassCount, AFailCount: Integer; AVerbose: Boolean);
begin
  APassCount := 0;
  AFailCount := 0;
  try
    ZModKatHashes(APassCount, AFailCount, AVerbose);
  except
    on E: Exception do
    begin
      Inc(AFailCount);
      DoStatus('FAIL modern KAT hashes exception: ' + E.Message);
    end;
  end;
  try
    ZModKatKdf(APassCount, AFailCount, AVerbose);
  except
    on E: Exception do
    begin
      Inc(AFailCount);
      DoStatus('FAIL modern KAT kdf exception: ' + E.Message);
    end;
  end;
  try
    ZModKatSymmetric(APassCount, AFailCount, AVerbose);
  except
    on E: Exception do
    begin
      Inc(AFailCount);
      DoStatus('FAIL modern KAT symmetric exception: ' + E.Message);
    end;
  end;
  try
    ZModKatUnifiedAead(APassCount, AFailCount, AVerbose);
  except
    on E: Exception do
    begin
      Inc(AFailCount);
      DoStatus('FAIL modern KAT unified AEAD exception: ' + E.Message);
    end;
  end;
  try
    ZModKatCurves(APassCount, AFailCount, AVerbose);
  except
    on E: Exception do
    begin
      Inc(AFailCount);
      DoStatus('FAIL modern KAT curves exception: ' + E.Message);
    end;
  end;
  try
    ZModKatSM2(APassCount, AFailCount, AVerbose);
  except
    on E: Exception do
    begin
      Inc(AFailCount);
      DoStatus('FAIL modern KAT SM2 exception: ' + E.Message);
    end;
  end;
  try
    ZModKatMLKEM(APassCount, AFailCount, AVerbose);
  except
    on E: Exception do
    begin
      Inc(AFailCount);
      DoStatus('FAIL modern KAT ML-KEM exception: ' + E.Message);
    end;
  end;
  try
    ZModKatMLDSA(APassCount, AFailCount, AVerbose);
  except
    on E: Exception do
    begin
      Inc(AFailCount);
      DoStatus('FAIL modern KAT ML-DSA exception: ' + E.Message);
    end;
  end;
  try
    ZModKatSLHDSA(APassCount, AFailCount, AVerbose);
  except
    on E: Exception do
    begin
      Inc(AFailCount);
      DoStatus('FAIL modern KAT SLH-DSA exception: ' + E.Message);
    end;
  end;
end;