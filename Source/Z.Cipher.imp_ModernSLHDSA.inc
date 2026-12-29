{
 * ============================================================================
 * Z.Cipher.imp_ModernSLHDSA.inc
 *
 * SLH-DSA (FIPS 205, formerly SPHINCS+) over the twelve standard parameter
 * sets (SHA2-128/192/256 s/f and SHAKE-128/192/256 s/f).
 *
 * Layering:
 *   WOTS+ (w = 16)  -> XMSS (height h') -> hypertree (d layers)
 *   FORS (k trees of height a) -> one-time / few-time signature layer
 *   H_msg / PRF_msg -> message digest and per-signature randomization
 *
 * Public keys are PK.seed || PK.root (2n bytes) and secret keys are
 * SK.seed || SK.prf || PK.seed || PK.root (4n bytes), matching FIPS 205.
 * All public APIs use the Pure SLH-DSA empty-context form M' =
 * 0x00 || 0x00 || M (FIPS 205 Algorithm 22).
 * ============================================================================
 *}

type
  TZModSlhAdrs = array [0 .. 31] of Byte;
  TZModSlhBuf32 = array [0 .. 31] of Byte;
  TZModSlhBuf64 = array [0 .. 63] of Byte;
  TZModSlhDigits = array [0 .. 66] of Byte;
  TZModSlhDigest = array [0 .. 63] of Byte;
  TZModSlhWotsBuf = array [0 .. 67 * 32 - 1] of Byte;
  TZModSlhForsRoots = array [0 .. 35 * 32 - 1] of Byte;

  TZModSlhParams = record
    UseShake: Boolean;    { True: SHAKE256 family; False: SHA-2 family }
    WideSha2: Boolean;    { True when n >= 24: H/T_l/H_msg/PRF_msg use SHA-512 }
    N, H, D, Hm, A, K, Lgw, M: Integer;
    Len1, Len2, WotsLen: Integer;
    PkLen, SkLen, SigLen: Integer;
  end;

const
  CZModSlhZeros: array [0 .. 127] of Byte = (
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);

{
 * Fill the parameter record for one of the twelve SLH-DSA variants.
 *}
function ZModSlhGetParams(Alg: TCryptoAlgId; out P: TZModSlhParams): Boolean;
begin
  FillPtr(@P, SizeOf(P), 0);
  Result := True;
  case Alg of
    caSLHDSA_SHA2_128s:
      begin
        P.UseShake := False; P.WideSha2 := False;
        P.N := 16; P.H := 63; P.D := 7; P.Hm := 9;
        P.A := 12; P.K := 14; P.Lgw := 4; P.M := 30;
      end;
    caSLHDSA_SHA2_128f:
      begin
        P.UseShake := False; P.WideSha2 := False;
        P.N := 16; P.H := 66; P.D := 22; P.Hm := 3;
        P.A := 6; P.K := 33; P.Lgw := 4; P.M := 34;
      end;
    caSLHDSA_SHA2_192s:
      begin
        P.UseShake := False; P.WideSha2 := True;
        P.N := 24; P.H := 63; P.D := 7; P.Hm := 9;
        P.A := 14; P.K := 17; P.Lgw := 4; P.M := 39;
      end;
    caSLHDSA_SHA2_192f:
      begin
        P.UseShake := False; P.WideSha2 := True;
        P.N := 24; P.H := 66; P.D := 22; P.Hm := 3;
        P.A := 8; P.K := 33; P.Lgw := 4; P.M := 42;
      end;
    caSLHDSA_SHA2_256s:
      begin
        P.UseShake := False; P.WideSha2 := True;
        P.N := 32; P.H := 64; P.D := 8; P.Hm := 8;
        P.A := 14; P.K := 22; P.Lgw := 4; P.M := 47;
      end;
    caSLHDSA_SHA2_256f:
      begin
        P.UseShake := False; P.WideSha2 := True;
        P.N := 32; P.H := 68; P.D := 17; P.Hm := 4;
        P.A := 9; P.K := 35; P.Lgw := 4; P.M := 49;
      end;
    caSLHDSA_SHAKE128s:
      begin
        P.UseShake := True; P.WideSha2 := False;
        P.N := 16; P.H := 63; P.D := 7; P.Hm := 9;
        P.A := 12; P.K := 14; P.Lgw := 4; P.M := 30;
      end;
    caSLHDSA_SHAKE128f:
      begin
        P.UseShake := True; P.WideSha2 := False;
        P.N := 16; P.H := 66; P.D := 22; P.Hm := 3;
        P.A := 6; P.K := 33; P.Lgw := 4; P.M := 34;
      end;
    caSLHDSA_SHAKE192s:
      begin
        P.UseShake := True; P.WideSha2 := False;
        P.N := 24; P.H := 63; P.D := 7; P.Hm := 9;
        P.A := 14; P.K := 17; P.Lgw := 4; P.M := 39;
      end;
    caSLHDSA_SHAKE192f:
      begin
        P.UseShake := True; P.WideSha2 := False;
        P.N := 24; P.H := 66; P.D := 22; P.Hm := 3;
        P.A := 8; P.K := 33; P.Lgw := 4; P.M := 42;
      end;
    caSLHDSA_SHAKE256s:
      begin
        P.UseShake := True; P.WideSha2 := False;
        P.N := 32; P.H := 64; P.D := 8; P.Hm := 8;
        P.A := 14; P.K := 22; P.Lgw := 4; P.M := 47;
      end;
    caSLHDSA_SHAKE256f:
      begin
        P.UseShake := True; P.WideSha2 := False;
        P.N := 32; P.H := 68; P.D := 17; P.Hm := 4;
        P.A := 9; P.K := 35; P.Lgw := 4; P.M := 49;
      end;
  else
    Result := False;
    Exit;
  end;

  P.Len1 := (8 * P.N + P.Lgw - 1) div P.Lgw; { 2n base-16 digits }
  if P.Lgw = 4 then
      P.Len2 := 3
  else
      P.Len2 := 0;
  P.WotsLen := P.Len1 + P.Len2;
  P.PkLen := 2 * P.N;
  P.SkLen := 4 * P.N;
  P.SigLen := (1 + P.K * (P.A + 1) + P.H + P.D * P.WotsLen) * P.N;
end;

{ ============================================================================ }
{ Address helpers (32-byte big-endian FIPS 205 ADRS)                           }
{ ============================================================================ }

procedure ZModSlhAdrsInit(var Adrs: TZModSlhAdrs);
begin
  FillPtr(@Adrs, SizeOf(Adrs), 0);
end;

procedure ZModSlhSetU32(var Adrs: TZModSlhAdrs; Offset, Value: Integer);
begin
  Adrs[Offset] := Byte(Value shr 24);
  Adrs[Offset + 1] := Byte(Value shr 16);
  Adrs[Offset + 2] := Byte(Value shr 8);
  Adrs[Offset + 3] := Byte(Value);
end;

function ZModSlhGetU32(const Adrs: TZModSlhAdrs; Offset: Integer): Integer;
begin
  Result := (Integer(Adrs[Offset]) shl 24) or
    (Integer(Adrs[Offset + 1]) shl 16) or
    (Integer(Adrs[Offset + 2]) shl 8) or
    Integer(Adrs[Offset + 3]);
end;

procedure ZModSlhAdrsSetLayer(var Adrs: TZModSlhAdrs; Layer: Integer);
begin
  ZModSlhSetU32(Adrs, 0, Layer);
end;

procedure ZModSlhAdrsSetTree(var Adrs: TZModSlhAdrs; Tree: UInt64);
var
  i: Integer;
begin
  { Tree field is 12 bytes at offset 4; values fit in the low 64 bits. }
  for i := 4 to 15 do
      Adrs[i] := 0;
  for i := 0 to 7 do
      Adrs[15 - i] := Byte(Tree shr (8 * i));
end;

procedure ZModSlhAdrsSetType(var Adrs: TZModSlhAdrs; AType: Integer);
begin
  ZModSlhSetU32(Adrs, 16, AType);
end;

procedure ZModSlhAdrsSetKeyPair(var Adrs: TZModSlhAdrs; KeyPair: Integer);
begin
  ZModSlhSetU32(Adrs, 20, KeyPair);
end;

procedure ZModSlhAdrsSetChain(var Adrs: TZModSlhAdrs; Chain: Integer);
begin
  ZModSlhSetU32(Adrs, 24, Chain);
end;

procedure ZModSlhAdrsSetHash(var Adrs: TZModSlhAdrs; HashIdx: Integer);
begin
  ZModSlhSetU32(Adrs, 28, HashIdx);
end;

procedure ZModSlhAdrsSetHeight(var Adrs: TZModSlhAdrs; Height: Integer);
begin
  ZModSlhSetU32(Adrs, 24, Height);
end;

procedure ZModSlhAdrsSetIndex(var Adrs: TZModSlhAdrs; Index: Integer);
begin
  ZModSlhSetU32(Adrs, 28, Index);
end;

{
 * Equivalent to Python's Address.with_type(): preserve layer and tree,
 * zero the type and the twelve type-specific bytes, then set the type.
 *}
procedure ZModSlhAdrsNewType(const Src: TZModSlhAdrs; AType: Integer;
  out Dst: TZModSlhAdrs);
var
  i: Integer;
begin
  for i := 0 to 15 do
      Dst[i] := Src[i];
  for i := 16 to 31 do
      Dst[i] := 0;
  ZModSlhAdrsSetType(Dst, AType);
end;

procedure ZModSlhAdrsSimple(var Adrs: TZModSlhAdrs; Layer: Integer;
  Tree: UInt64; AType: Integer);
begin
  ZModSlhAdrsInit(Adrs);
  ZModSlhAdrsSetLayer(Adrs, Layer);
  ZModSlhAdrsSetTree(Adrs, Tree);
  ZModSlhAdrsSetType(Adrs, AType);
end;

{
 * FIPS 205 compressed address: data[3:4] || data[8:16] || data[19:32].
 *}
procedure ZModSlhCompactAddress(const Adrs: TZModSlhAdrs;
  out Compact: array of Byte);
var
  i: Integer;
begin
  Compact[0] := Adrs[3];
  for i := 0 to 7 do
      Compact[1 + i] := Adrs[8 + i];
  for i := 0 to 12 do
      Compact[9 + i] := Adrs[19 + i];
end;

{ ============================================================================ }
{ FIPS 205 hash functions: PRF, F, H, T_l, H_msg, PRF_msg                     }
{ ============================================================================ }

{
 * PRF(PK.seed, SK.seed, ADRS) -> n bytes.
 * SHAKE family: SHAKE256(PK.seed || ADRS || SK.seed).
 * SHA2 family : SHA-256(PK.seed || 0^(64-n) || cADRS || SK.seed)[:n].
 *}
procedure ZModSlhPRF(const Par: TZModSlhParams; pkSeed, skSeed: PByte;
  const Adrs: TZModSlhAdrs; OutBuf: PByte);
var
  ctxK: TZModKeccakCtx;
  ctx: TZModSha256Ctx;
  dig: TSHA256Digest;
  compact: array [0 .. 21] of Byte;
begin
  if Par.UseShake then
    begin
      ZModKeccakInit(ctxK, 136);
      ZModKeccakAbsorb(ctxK, pkSeed, Par.N);
      ZModKeccakAbsorb(ctxK, @Adrs[0], 32);
      ZModKeccakAbsorb(ctxK, skSeed, Par.N);
      ZModKeccakFinalize(ctxK, $1F);
      ZModKeccakSqueeze(ctxK, OutBuf, Par.N);
      ZModSecureZero(@ctxK, SizeOf(ctxK));
    end
  else
    begin
      ZModSlhCompactAddress(Adrs, compact);
      ZModSha256Init(ctx);
      ZModSha256Update(ctx, pkSeed, Par.N);
      ZModSha256Update(ctx, @CZModSlhZeros[0], 64 - Par.N);
      ZModSha256Update(ctx, @compact[0], 22);
      ZModSha256Update(ctx, skSeed, Par.N);
      ZModSha256Final(ctx, dig);
      CopyPtr(@dig[0], OutBuf, NativeUInt(Par.N));
      ZModSecureZero(@dig[0], SizeOf(dig));
    end;
end;

{
 * F(PK.seed, ADRS, M1) -> n bytes.
 *}
procedure ZModSlhF(const Par: TZModSlhParams; pkSeed: PByte;
  const Adrs: TZModSlhAdrs; Msg: PByte; OutBuf: PByte);
var
  ctxK: TZModKeccakCtx;
  ctx: TZModSha256Ctx;
  dig: TSHA256Digest;
  compact: array [0 .. 21] of Byte;
begin
  if Par.UseShake then
    begin
      ZModKeccakInit(ctxK, 136);
      ZModKeccakAbsorb(ctxK, pkSeed, Par.N);
      ZModKeccakAbsorb(ctxK, @Adrs[0], 32);
      ZModKeccakAbsorb(ctxK, Msg, Par.N);
      ZModKeccakFinalize(ctxK, $1F);
      ZModKeccakSqueeze(ctxK, OutBuf, Par.N);
      ZModSecureZero(@ctxK, SizeOf(ctxK));
    end
  else
    begin
      ZModSlhCompactAddress(Adrs, compact);
      ZModSha256Init(ctx);
      ZModSha256Update(ctx, pkSeed, Par.N);
      ZModSha256Update(ctx, @CZModSlhZeros[0], 64 - Par.N);
      ZModSha256Update(ctx, @compact[0], 22);
      ZModSha256Update(ctx, Msg, Par.N);
      ZModSha256Final(ctx, dig);
      CopyPtr(@dig[0], OutBuf, NativeUInt(Par.N));
      ZModSecureZero(@dig[0], SizeOf(dig));
    end;
end;

{
 * H(PK.seed, ADRS, M) and T_l(PK.seed, ADRS, M) share the same construction
 * but use different address types and message lengths.
 * SHAKE family: SHAKE256(PK.seed || ADRS || M).
 * SHA2-128    : SHA-256(PK.seed || 0^(64-n) || cADRS || M)[:n].
 * SHA2-192/256: SHA-512(PK.seed || 0^(128-n) || cADRS || M)[:n].
 *}
procedure ZModSlhH(const Par: TZModSlhParams; pkSeed: PByte;
  const Adrs: TZModSlhAdrs; Msg: PByte; MsgLen: Integer; OutBuf: PByte);
var
  ctxK: TZModKeccakCtx;
  ctx256: TZModSha256Ctx;
  ctx512: TZModSha512Ctx;
  dig256: TSHA256Digest;
  dig512: TSHA512Digest;
  compact: array [0 .. 21] of Byte;
begin
  if Par.UseShake then
    begin
      ZModKeccakInit(ctxK, 136);
      ZModKeccakAbsorb(ctxK, pkSeed, Par.N);
      ZModKeccakAbsorb(ctxK, @Adrs[0], 32);
      ZModKeccakAbsorb(ctxK, Msg, MsgLen);
      ZModKeccakFinalize(ctxK, $1F);
      ZModKeccakSqueeze(ctxK, OutBuf, Par.N);
      ZModSecureZero(@ctxK, SizeOf(ctxK));
    end
  else if not Par.WideSha2 then
    begin
      ZModSlhCompactAddress(Adrs, compact);
      ZModSha256Init(ctx256);
      ZModSha256Update(ctx256, pkSeed, Par.N);
      ZModSha256Update(ctx256, @CZModSlhZeros[0], 64 - Par.N);
      ZModSha256Update(ctx256, @compact[0], 22);
      if MsgLen > 0 then
          ZModSha256Update(ctx256, Msg, MsgLen);
      ZModSha256Final(ctx256, dig256);
      CopyPtr(@dig256[0], OutBuf, NativeUInt(Par.N));
      ZModSecureZero(@dig256[0], SizeOf(dig256));
    end
  else
    begin
      ZModSlhCompactAddress(Adrs, compact);
      ZModSha512Init(ctx512);
      ZModSha512Update(ctx512, pkSeed, Par.N);
      ZModSha512Update(ctx512, @CZModSlhZeros[0], 128 - Par.N);
      ZModSha512Update(ctx512, @compact[0], 22);
      if MsgLen > 0 then
          ZModSha512Update(ctx512, Msg, MsgLen);
      ZModSha512Final(ctx512, dig512);
      CopyPtr(@dig512[0], OutBuf, NativeUInt(Par.N));
      ZModSecureZero(@dig512[0], SizeOf(dig512));
    end;
end;

{
 * PRF_msg(SK.prf, opt_rand, M') -> n bytes, where M' = 0x00 || 0x00 || Msg.
 * SHAKE family: SHAKE256(K || opt_rand || 0x00 || 0x00 || Msg).
 * SHA2-128    : HMAC-SHA256(K, opt_rand || 0x00 || 0x00 || Msg)[:n].
 * SHA2-192/256: HMAC-SHA512(K, opt_rand || 0x00 || 0x00 || Msg)[:n].
 *}
procedure ZModSlhPRFMsg(const Par: TZModSlhParams; skPrf, optRand: PByte;
  Msg: PByte; MsgLen: Integer; OutBuf: PByte);
var
  ctxK: TZModKeccakCtx;
  hm256: TZModHmacSha256Ctx;
  hm512: TZModHmacSha512Ctx;
  dig256: TSHA256Digest;
  dig512: TSHA512Digest;
  prefix: array [0 .. 1] of Byte;
begin
  prefix[0] := 0;
  prefix[1] := 0;
  if Par.UseShake then
    begin
      ZModKeccakInit(ctxK, 136);
      ZModKeccakAbsorb(ctxK, skPrf, Par.N);
      ZModKeccakAbsorb(ctxK, optRand, Par.N);
      ZModKeccakAbsorb(ctxK, @prefix[0], 2);
      ZModKeccakAbsorb(ctxK, Msg, MsgLen);
      ZModKeccakFinalize(ctxK, $1F);
      ZModKeccakSqueeze(ctxK, OutBuf, Par.N);
      ZModSecureZero(@ctxK, SizeOf(ctxK));
    end
  else if not Par.WideSha2 then
    begin
      ZModHmacSha256Init(hm256, skPrf, Par.N);
      ZModHmacSha256Update(hm256, optRand, Par.N);
      ZModHmacSha256Update(hm256, @prefix[0], 2);
      if MsgLen > 0 then
          ZModHmacSha256Update(hm256, Msg, MsgLen);
      dig256 := ZModHmacSha256Final(hm256);
      CopyPtr(@dig256[0], OutBuf, NativeUInt(Par.N));
      ZModSecureZero(@dig256[0], SizeOf(dig256));
    end
  else
    begin
      ZModHmacSha512Init(hm512, skPrf, Par.N);
      ZModSha512Update(hm512.Inner, optRand, Par.N);
      ZModSha512Update(hm512.Inner, @prefix[0], 2);
      if MsgLen > 0 then
          ZModSha512Update(hm512.Inner, Msg, MsgLen);
      dig512 := ZModHmacSha512Final(hm512);
      CopyPtr(@dig512[0], OutBuf, NativeUInt(Par.N));
      ZModSecureZero(@dig512[0], SizeOf(dig512));
    end;
end;

{
 * H_msg(R, PK.seed, PK.root, M') -> m bytes, M' = 0x00 || 0x00 || Msg.
 * SHAKE family: SHAKE256(R || PK.seed || PK.root || M')[0..m-1].
 * SHA2-128    : MGF1-SHA256(R || PK.seed || SHA-256(R || PK.seed || PK.root || M')).
 * SHA2-192/256: MGF1-SHA512(R || PK.seed || SHA-512(R || PK.seed || PK.root || M')).
 *}
procedure ZModSlhHMsg(const Par: TZModSlhParams; R, pkSeed, pkRoot: PByte;
  Msg: PByte; MsgLen: Integer; OutBuf: PByte);
var
  ctxK: TZModKeccakCtx;
  ctx256: TZModSha256Ctx;
  ctx512: TZModSha512Ctx;
  inner256: TSHA256Digest;
  inner512: TSHA512Digest;
  dig256: TSHA256Digest;
  dig512: TSHA512Digest;
  prefix: array [0 .. 1] of Byte;
  counter: DWORD;
  outPos, take, hashLen, innerLen: Integer;
  ctr: array [0 .. 3] of Byte;
begin
  prefix[0] := 0;
  prefix[1] := 0;
  if Par.UseShake then
    begin
      ZModKeccakInit(ctxK, 136);
      ZModKeccakAbsorb(ctxK, R, Par.N);
      ZModKeccakAbsorb(ctxK, pkSeed, Par.N);
      ZModKeccakAbsorb(ctxK, pkRoot, Par.N);
      ZModKeccakAbsorb(ctxK, @prefix[0], 2);
      ZModKeccakAbsorb(ctxK, Msg, MsgLen);
      ZModKeccakFinalize(ctxK, $1F);
      ZModKeccakSqueeze(ctxK, OutBuf, Par.M);
      ZModSecureZero(@ctxK, SizeOf(ctxK));
    end
  else if not Par.WideSha2 then
    begin
      { Inner SHA-256 digest. }
      ZModSha256Init(ctx256);
      ZModSha256Update(ctx256, R, Par.N);
      ZModSha256Update(ctx256, pkSeed, Par.N);
      ZModSha256Update(ctx256, pkRoot, Par.N);
      ZModSha256Update(ctx256, @prefix[0], 2);
      if MsgLen > 0 then
          ZModSha256Update(ctx256, Msg, MsgLen);
      ZModSha256Final(ctx256, inner256);
      innerLen := 32;
      hashLen := 32;

      { MGF1-SHA256 over R || PK.seed || inner. }
      outPos := 0;
      counter := 0;
      while outPos < Par.M do
        begin
          ctr[0] := Byte(counter shr 24);
          ctr[1] := Byte(counter shr 16);
          ctr[2] := Byte(counter shr 8);
          ctr[3] := Byte(counter);
          ZModSha256Init(ctx256);
          ZModSha256Update(ctx256, R, Par.N);
          ZModSha256Update(ctx256, pkSeed, Par.N);
          ZModSha256Update(ctx256, @inner256[0], innerLen);
          ZModSha256Update(ctx256, @ctr[0], 4);
          ZModSha256Final(ctx256, dig256);
          take := Par.M - outPos;
          if take > hashLen then
              take := hashLen;
          CopyPtr(@dig256[0], Pointer(NativeUInt(OutBuf) + NativeUInt(outPos)),
            NativeUInt(take));
          Inc(outPos, take);
          Inc(counter);
        end;
      ZModSecureZero(@inner256[0], SizeOf(inner256));
      ZModSecureZero(@dig256[0], SizeOf(dig256));
    end
  else
    begin
      { Inner SHA-512 digest. }
      ZModSha512Init(ctx512);
      ZModSha512Update(ctx512, R, Par.N);
      ZModSha512Update(ctx512, pkSeed, Par.N);
      ZModSha512Update(ctx512, pkRoot, Par.N);
      ZModSha512Update(ctx512, @prefix[0], 2);
      if MsgLen > 0 then
          ZModSha512Update(ctx512, Msg, MsgLen);
      ZModSha512Final(ctx512, inner512);
      innerLen := 64;
      hashLen := 64;

      { MGF1-SHA512 over R || PK.seed || inner. }
      outPos := 0;
      counter := 0;
      while outPos < Par.M do
        begin
          ctr[0] := Byte(counter shr 24);
          ctr[1] := Byte(counter shr 16);
          ctr[2] := Byte(counter shr 8);
          ctr[3] := Byte(counter);
          ZModSha512Init(ctx512);
          ZModSha512Update(ctx512, R, Par.N);
          ZModSha512Update(ctx512, pkSeed, Par.N);
          ZModSha512Update(ctx512, @inner512[0], innerLen);
          ZModSha512Update(ctx512, @ctr[0], 4);
          ZModSha512Final(ctx512, dig512);
          take := Par.M - outPos;
          if take > hashLen then
              take := hashLen;
          CopyPtr(@dig512[0], Pointer(NativeUInt(OutBuf) + NativeUInt(outPos)),
            NativeUInt(take));
          Inc(outPos, take);
          Inc(counter);
        end;
      ZModSecureZero(@inner512[0], SizeOf(inner512));
      ZModSecureZero(@dig512[0], SizeOf(dig512));
    end;
end;

{ ============================================================================ }
{ Bit helpers                                                                  }
{ ============================================================================ }

{
 * FIPS 205 base_2b: split the big-endian bit string in Msg into OutLen
 * digits of B bits each (MSB first).
 *}
procedure ZModSlhBase2b(Msg: PByte; B, OutLen: Integer;
  var Digits: array of Byte);
var
  i, j, bitPos, v, bit: Integer;
begin
  for i := 0 to OutLen - 1 do
    begin
      v := 0;
      for j := 0 to B - 1 do
        begin
          bitPos := i * B + j;
          bit := (Msg[bitPos shr 3] shr (7 - (bitPos and 7))) and 1;
          v := (v shl 1) or bit;
        end;
      Digits[i] := Byte(v);
    end;
end;

{
 * Same as base_2b but keeps full-width integer digits.  FORS indices have
 * a up to 14 bits and therefore do not fit in a Byte.
 *}
procedure ZModSlhBase2bInt(Msg: PByte; B, OutLen: Integer;
  var Digits: array of Integer);
var
  i, j, bitPos, v, bit: Integer;
begin
  for i := 0 to OutLen - 1 do
    begin
      v := 0;
      for j := 0 to B - 1 do
        begin
          bitPos := i * B + j;
          bit := (Msg[bitPos shr 3] shr (7 - (bitPos and 7))) and 1;
          v := (v shl 1) or bit;
        end;
      Digits[i] := v;
    end;
end;

{
 * Read a big-endian unsigned integer of LenBytes (<= 8) bytes.
 *}
function ZModSlhReadBE64(P: PByte; LenBytes: Integer): UInt64;
var
  i: Integer;
begin
  Result := 0;
  for i := 0 to LenBytes - 1 do
      Result := (Result shl 8) or UInt64(P[i]);
end;

{ ============================================================================ }
{ WOTS+                                                                       }
{ ============================================================================ }

{
 * Convert a message digest into WOTS+ digits (base 16 digits followed by the
 * 3-digit checksum).
 *}
procedure ZModSlhWotsFormatMsg(const Par: TZModSlhParams; Msg: PByte;
  out Digits: TZModSlhDigits);
var
  i, csum, shiftBits, bytesLen: Integer;
  csumBytes: array [0 .. 1] of Byte;
  csumDigits: array [0 .. 2] of Byte;
begin
  FillPtr(@Digits[0], SizeOf(Digits), 0);
  ZModSlhBase2b(Msg, Par.Lgw, Par.Len1, Digits);
  csum := 0;
  for i := 0 to Par.Len1 - 1 do
      Inc(csum, (1 shl Par.Lgw) - 1 - Integer(Digits[i]));

  { FIPS 205 Algorithm 6 checksum padding.  For w=16, len2=3 this is a
    left shift by 4 followed by a big-endian 2-byte conversion. }
  shiftBits := (8 - ((Par.Len2 * Par.Lgw) mod 8)) mod 8;
  csum := csum shl shiftBits;
  bytesLen := (Par.Len2 * Par.Lgw + 7) div 8;
  if bytesLen = 2 then
    begin
      csumBytes[0] := Byte((csum shr 8) and $FF);
      csumBytes[1] := Byte(csum and $FF);
      ZModSlhBase2b(@csumBytes[0], Par.Lgw, Par.Len2, csumDigits);
      for i := 0 to Par.Len2 - 1 do
          Digits[Par.Len1 + i] := csumDigits[i];
    end;
end;

{
 * Iterate a WOTS+ hash chain from step StartStep for StepCount steps.
 * ADRS is updated in place; the address type and key pair fields are
 * expected to be set by the caller.
 *}
procedure ZModSlhWotsChain(const Par: TZModSlhParams; pkSeed: PByte;
  var Adrs: TZModSlhAdrs; StartStep, StepCount: Integer;
  InVal, OutVal: PByte);
var
  cur, nxt: TZModSlhBuf32;
  j: Integer;
begin
  CopyPtr(InVal, @cur[0], NativeUInt(Par.N));
  for j := StartStep to StartStep + StepCount - 1 do
    begin
      ZModSlhAdrsSetHash(Adrs, j);
      ZModSlhF(Par, pkSeed, Adrs, @cur[0], @nxt[0]);
      CopyPtr(@nxt[0], @cur[0], NativeUInt(Par.N));
    end;
  CopyPtr(@cur[0], OutVal, NativeUInt(Par.N));
  ZModSecureZero(@cur[0], SizeOf(cur));
  ZModSecureZero(@nxt[0], SizeOf(nxt));
end;

{
 * WOTS+ public key generation.
 *}
procedure ZModSlhWotsPk(const Par: TZModSlhParams; skSeed, pkSeed: PByte;
  const BaseAdrs: TZModSlhAdrs; KeyPair: Integer; OutPk: PByte);
var
  adrsHash, adrsPrf, adrsPk: TZModSlhAdrs;
  skVal: TZModSlhBuf32;
  tmp: TZModSlhWotsBuf;
  i: Integer;
begin
  ZModSlhAdrsNewType(BaseAdrs, 5, adrsPrf);
  ZModSlhAdrsSetKeyPair(adrsPrf, KeyPair);

  ZModSlhAdrsNewType(BaseAdrs, 0, adrsHash);
  ZModSlhAdrsSetKeyPair(adrsHash, KeyPair);

  for i := 0 to Par.WotsLen - 1 do
    begin
      ZModSlhAdrsSetChain(adrsPrf, i);
      ZModSlhPRF(Par, pkSeed, skSeed, adrsPrf, @skVal[0]);

      ZModSlhAdrsSetChain(adrsHash, i);
      ZModSlhWotsChain(Par, pkSeed, adrsHash, 0, (1 shl Par.Lgw) - 1,
        @skVal[0], @tmp[i * Par.N]);
    end;

  ZModSlhAdrsNewType(BaseAdrs, 1, adrsPk);
  ZModSlhAdrsSetKeyPair(adrsPk, KeyPair);
  ZModSlhH(Par, pkSeed, adrsPk, @tmp[0], Par.WotsLen * Par.N, OutPk);

  ZModSecureZero(@skVal[0], SizeOf(skVal));
  ZModSecureZero(@tmp[0], SizeOf(tmp));
end;

{
 * WOTS+ signing: write the wotsLen * n byte signature to OutSig.
 *}
procedure ZModSlhWotsSign(const Par: TZModSlhParams; MsgDigest: PByte;
  skSeed, pkSeed: PByte; const BaseAdrs: TZModSlhAdrs; KeyPair: Integer;
  OutSig: PByte);
var
  Digits: TZModSlhDigits;
  adrsHash, adrsPrf: TZModSlhAdrs;
  skVal: TZModSlhBuf32;
  i: Integer;
begin
  ZModSlhWotsFormatMsg(Par, MsgDigest, Digits);

  ZModSlhAdrsNewType(BaseAdrs, 5, adrsPrf);
  ZModSlhAdrsSetKeyPair(adrsPrf, KeyPair);

  ZModSlhAdrsNewType(BaseAdrs, 0, adrsHash);
  ZModSlhAdrsSetKeyPair(adrsHash, KeyPair);

  for i := 0 to Par.WotsLen - 1 do
    begin
      ZModSlhAdrsSetChain(adrsPrf, i);
      ZModSlhPRF(Par, pkSeed, skSeed, adrsPrf, @skVal[0]);

      ZModSlhAdrsSetChain(adrsHash, i);
      ZModSlhWotsChain(Par, pkSeed, adrsHash, 0, Integer(Digits[i]),
        @skVal[0], Pointer(NativeUInt(OutSig) + NativeUInt(i * Par.N)));
    end;

  ZModSecureZero(@skVal[0], SizeOf(skVal));
end;

{
 * Recover the WOTS+ public key from a signature.
 *}
procedure ZModSlhWotsPkFromSign(const Par: TZModSlhParams; Sig: PByte;
  MsgDigest, pkSeed: PByte; const BaseAdrs: TZModSlhAdrs; KeyPair: Integer;
  OutPk: PByte);
var
  Digits: TZModSlhDigits;
  adrsHash, adrsPk: TZModSlhAdrs;
  tmp: TZModSlhWotsBuf;
  i: Integer;
begin
  ZModSlhWotsFormatMsg(Par, MsgDigest, Digits);

  ZModSlhAdrsNewType(BaseAdrs, 0, adrsHash);
  ZModSlhAdrsSetKeyPair(adrsHash, KeyPair);

  for i := 0 to Par.WotsLen - 1 do
    begin
      ZModSlhAdrsSetChain(adrsHash, i);
      ZModSlhWotsChain(Par, pkSeed, adrsHash, Integer(Digits[i]),
        (1 shl Par.Lgw) - 1 - Integer(Digits[i]),
        Pointer(NativeUInt(Sig) + NativeUInt(i * Par.N)),
        @tmp[i * Par.N]);
    end;

  ZModSlhAdrsNewType(BaseAdrs, 1, adrsPk);
  ZModSlhAdrsSetKeyPair(adrsPk, KeyPair);
  ZModSlhH(Par, pkSeed, adrsPk, @tmp[0], Par.WotsLen * Par.N, OutPk);

  ZModSecureZero(@tmp[0], SizeOf(tmp));
end;

{ ============================================================================ }
{ XMSS                                                                        }
{ ============================================================================ }

{
 * Merkle tree node of the XMSS tree at height Dep with index Cur.
 *}
procedure ZModSlhXmssNode(const Par: TZModSlhParams; skSeed, pkSeed: PByte;
  Cur, Dep: Integer; const BaseAdrs: TZModSlhAdrs; out Node: TZModSlhBuf32);
var
  left, right: TZModSlhBuf32;
  adrs: TZModSlhAdrs;
  buf: TZModSlhBuf64;
begin
  if Dep = 0 then
    begin
      ZModSlhWotsPk(Par, skSeed, pkSeed, BaseAdrs, Cur, @Node[0]);
      Exit;
    end;

  ZModSlhXmssNode(Par, skSeed, pkSeed, Cur * 2, Dep - 1, BaseAdrs, left);
  ZModSlhXmssNode(Par, skSeed, pkSeed, Cur * 2 + 1, Dep - 1, BaseAdrs, right);

  ZModSlhAdrsNewType(BaseAdrs, 2, adrs);
  ZModSlhAdrsSetHeight(adrs, Dep);
  ZModSlhAdrsSetIndex(adrs, Cur);
  CopyPtr(@left[0], @buf[0], NativeUInt(Par.N));
  CopyPtr(@right[0], @buf[Par.N], NativeUInt(Par.N));
  ZModSlhH(Par, pkSeed, adrs, @buf[0], 2 * Par.N, @Node[0]);
end;

{
 * XMSS signature layout: WOTS+ signature || h' authentication nodes.
 *}
procedure ZModSlhXmssSign(const Par: TZModSlhParams; MsgDigest: PByte;
  skSeed, pkSeed: PByte; Idx: Integer; const BaseAdrs: TZModSlhAdrs;
  OutSig: PByte);
var
  node: TZModSlhBuf32;
  wotsLen, offset, j, sib: Integer;
begin
  wotsLen := Par.WotsLen * Par.N;
  ZModSlhWotsSign(Par, MsgDigest, skSeed, pkSeed, BaseAdrs, Idx, OutSig);

  offset := wotsLen;
  for j := 0 to Par.Hm - 1 do
    begin
      sib := (Idx shr j) xor 1;
      ZModSlhXmssNode(Par, skSeed, pkSeed, sib, j, BaseAdrs, node);
      CopyPtr(@node[0], Pointer(NativeUInt(OutSig) + NativeUInt(offset)),
        NativeUInt(Par.N));
      Inc(offset, Par.N);
    end;
end;

{
 * Recompute the XMSS root from an XMSS signature.
 *}
procedure ZModSlhXmssPkFromSign(const Par: TZModSlhParams; Idx: Integer;
  Sig, MsgDigest, pkSeed: PByte; const BaseAdrs: TZModSlhAdrs;
  out Pk: TZModSlhBuf32);
var
  node, tmpNode: TZModSlhBuf32;
  adrs: TZModSlhAdrs;
  buf: TZModSlhBuf64;
  wotsLen, curIndex, j, k: Integer;
  auth: PByte;
begin
  wotsLen := Par.WotsLen * Par.N;
  ZModSlhWotsPkFromSign(Par, Sig, MsgDigest, pkSeed, BaseAdrs, Idx,
    @node[0]);

  ZModSlhAdrsNewType(BaseAdrs, 2, adrs);
  curIndex := Idx;

  for j := 0 to Par.Hm - 1 do
    begin
      curIndex := curIndex shr 1;
      ZModSlhAdrsSetHeight(adrs, j + 1);
      ZModSlhAdrsSetIndex(adrs, curIndex);

      auth := Pointer(NativeUInt(Sig) + NativeUInt(wotsLen + j * Par.N));
      if ((Idx shr j) and 1) = 0 then
        begin
          CopyPtr(@node[0], @buf[0], NativeUInt(Par.N));
          CopyPtr(auth, @buf[Par.N], NativeUInt(Par.N));
        end
      else
        begin
          CopyPtr(auth, @buf[0], NativeUInt(Par.N));
          CopyPtr(@node[0], @buf[Par.N], NativeUInt(Par.N));
        end;

      { Reuse tmpNode so the H input buffer is never overwritten in place. }
      ZModSlhH(Par, pkSeed, adrs, @buf[0], 2 * Par.N, @tmpNode[0]);
      CopyPtr(@tmpNode[0], @node[0], NativeUInt(Par.N));
    end;
  CopyPtr(@node[0], @Pk[0], NativeUInt(Par.N));
end;

{ ============================================================================ }
{ FORS                                                                        }
{ ============================================================================ }

{
 * PRF(PK.seed, SK.seed, FORS_PRF_ADRS) for the leaf with global index Idx.
 *}
procedure ZModSlhForsSecret(const Par: TZModSlhParams; pkSeed, skSeed: PByte;
  const TreeAdrs: TZModSlhAdrs; Idx: Integer; OutSk: PByte);
var
  adrs: TZModSlhAdrs;
  kp: Integer;
begin
  kp := ZModSlhGetU32(TreeAdrs, 20);
  ZModSlhAdrsNewType(TreeAdrs, 6, adrs);
  ZModSlhAdrsSetKeyPair(adrs, kp);
  ZModSlhAdrsSetIndex(adrs, Idx);
  ZModSlhPRF(Par, pkSeed, skSeed, adrs, OutSk);
end;

{
 * FORS binary tree node: Dep=0 is a leaf, Dep>0 is an internal node.
 * Cur is the global tree index at the given height.
 *}
procedure ZModSlhForsNode(const Par: TZModSlhParams; pkSeed, skSeed: PByte;
  Cur, Dep: Integer; const TreeAdrs: TZModSlhAdrs; out Node: TZModSlhBuf32);
var
  left, right, skVal: TZModSlhBuf32;
  adrs: TZModSlhAdrs;
  buf: TZModSlhBuf64;
  kp: Integer;
begin
  kp := ZModSlhGetU32(TreeAdrs, 20);
  if Dep = 0 then
    begin
      ZModSlhForsSecret(Par, pkSeed, skSeed, TreeAdrs, Cur, @skVal[0]);
      ZModSlhAdrsNewType(TreeAdrs, 3, adrs);
      ZModSlhAdrsSetKeyPair(adrs, kp);
      ZModSlhAdrsSetHeight(adrs, 0);
      ZModSlhAdrsSetIndex(adrs, Cur);
      ZModSlhF(Par, pkSeed, adrs, @skVal[0], @Node[0]);
      Exit;
    end;

  ZModSlhForsNode(Par, pkSeed, skSeed, Cur * 2, Dep - 1, TreeAdrs, left);
  ZModSlhForsNode(Par, pkSeed, skSeed, Cur * 2 + 1, Dep - 1, TreeAdrs, right);

  ZModSlhAdrsNewType(TreeAdrs, 3, adrs);
  ZModSlhAdrsSetKeyPair(adrs, kp);
  ZModSlhAdrsSetHeight(adrs, Dep);
  ZModSlhAdrsSetIndex(adrs, Cur);
  CopyPtr(@left[0], @buf[0], NativeUInt(Par.N));
  CopyPtr(@right[0], @buf[Par.N], NativeUInt(Par.N));
  ZModSlhH(Par, pkSeed, adrs, @buf[0], 2 * Par.N, @Node[0]);
end;

{
 * FORS signature: for each of k trees, the selected leaf secret followed by
 * the a authentication nodes of that tree.
 *}
procedure ZModSlhForsSign(const Par: TZModSlhParams; Md: PByte;
  skSeed, pkSeed: PByte; const TreeAdrs: TZModSlhAdrs; OutSig: PByte);
var
  indices: array [0 .. 34] of Integer;
  node: TZModSlhBuf32;
  i, j, idxVal, s, cur, offset, globalIdx: Integer;
begin
  ZModSlhBase2bInt(Md, Par.A, Par.K, indices);
  offset := 0;
  for i := 0 to Par.K - 1 do
    begin
      idxVal := indices[i];
      globalIdx := (i shl Par.A) + idxVal;
      ZModSlhForsSecret(Par, pkSeed, skSeed, TreeAdrs, globalIdx,
        Pointer(NativeUInt(OutSig) + NativeUInt(offset)));
      Inc(offset, Par.N);

      for j := 0 to Par.A - 1 do
        begin
          s := (idxVal shr j) xor 1;
          cur := (i shl (Par.A - j)) + s;
          ZModSlhForsNode(Par, pkSeed, skSeed, cur, j, TreeAdrs, node);
          CopyPtr(@node[0], Pointer(NativeUInt(OutSig) + NativeUInt(offset)),
            NativeUInt(Par.N));
          Inc(offset, Par.N);
        end;
    end;
end;

{
 * Recompute the FORS public key (root of the k-tree forest) from a FORS
 * signature, then compress the k roots with T_l.
 *}
procedure ZModSlhForsPkFromSign(const Par: TZModSlhParams; ForsSig, Md,
  pkSeed: PByte; const TreeAdrs: TZModSlhAdrs; out Pk: TZModSlhBuf32);
var
  indices: array [0 .. 34] of Integer;
  node: TZModSlhBuf32;
  roots: TZModSlhForsRoots;
  adrsF, adrsH, adrsRoots: TZModSlhAdrs;
  buf: TZModSlhBuf64;
  i, j, idxVal, globalIdx, curIndex, kp, sigLenPerTree, rootLen: Integer;
  leafSig, auth: PByte;
begin
  ZModSlhBase2bInt(Md, Par.A, Par.K, indices);
  kp := ZModSlhGetU32(TreeAdrs, 20);
  sigLenPerTree := (Par.A + 1) * Par.N;
  rootLen := 0;

  for i := 0 to Par.K - 1 do
    begin
      idxVal := indices[i];
      globalIdx := (i shl Par.A) + idxVal;
      leafSig := Pointer(NativeUInt(ForsSig) + NativeUInt(i * sigLenPerTree));

      ZModSlhAdrsNewType(TreeAdrs, 3, adrsF);
      ZModSlhAdrsSetKeyPair(adrsF, kp);
      ZModSlhAdrsSetHeight(adrsF, 0);
      ZModSlhAdrsSetIndex(adrsF, globalIdx);
      ZModSlhF(Par, pkSeed, adrsF, leafSig, @node[0]);

      curIndex := globalIdx;
      for j := 0 to Par.A - 1 do
        begin
          curIndex := curIndex shr 1;
          ZModSlhAdrsNewType(TreeAdrs, 3, adrsH);
          ZModSlhAdrsSetKeyPair(adrsH, kp);
          ZModSlhAdrsSetHeight(adrsH, j + 1);
          ZModSlhAdrsSetIndex(adrsH, curIndex);

          auth := Pointer(NativeUInt(leafSig) + NativeUInt((j + 1) * Par.N));
          if ((idxVal shr j) and 1) = 0 then
            begin
              CopyPtr(@node[0], @buf[0], NativeUInt(Par.N));
              CopyPtr(auth, @buf[Par.N], NativeUInt(Par.N));
            end
          else
            begin
              CopyPtr(auth, @buf[0], NativeUInt(Par.N));
              CopyPtr(@node[0], @buf[Par.N], NativeUInt(Par.N));
            end;
          ZModSlhH(Par, pkSeed, adrsH, @buf[0], 2 * Par.N, @node[0]);
        end;

      CopyPtr(@node[0], @roots[rootLen], NativeUInt(Par.N));
      Inc(rootLen, Par.N);
    end;

  ZModSlhAdrsNewType(TreeAdrs, 4, adrsRoots);
  ZModSlhAdrsSetKeyPair(adrsRoots, kp);
  ZModSlhH(Par, pkSeed, adrsRoots, @roots[0], rootLen, @Pk[0]);
end;

{ ============================================================================ }
{ Hypertree                                                                   }
{ ============================================================================ }

{
 * Hypertree signature: d XMSS signatures, one per layer.
 * Layer 0 signs MsgDigest with leaf index LeafIdx in the bottom tree TreeIdx;
 * upper layers sign the previous layer root with the low h' bits of the
 * current tree index as the leaf index.
 *}
procedure ZModSlhHyperTreeSign(const Par: TZModSlhParams; MsgDigest: PByte;
  skSeed, pkSeed: PByte; TreeIdx: UInt64; LeafIdx: Integer; OutSig: PByte);
var
  adrs: TZModSlhAdrs;
  root: TZModSlhBuf32;
  curTree: UInt64;
  curLeaf, xmssLen, offset, j: Integer;
begin
  xmssLen := (Par.Hm + Par.WotsLen) * Par.N;
  curTree := TreeIdx;
  curLeaf := LeafIdx;

  ZModSlhAdrsSimple(adrs, 0, curTree, 0);
  ZModSlhXmssSign(Par, MsgDigest, skSeed, pkSeed, curLeaf, adrs, OutSig);
  ZModSlhXmssPkFromSign(Par, curLeaf, OutSig, MsgDigest, pkSeed, adrs, root);

  offset := xmssLen;
  for j := 1 to Par.D - 1 do
    begin
      curLeaf := Integer(curTree and UInt64((1 shl Par.Hm) - 1));
      curTree := curTree shr Par.Hm;
      ZModSlhAdrsSimple(adrs, j, curTree, 0);
      ZModSlhXmssSign(Par, @root[0], skSeed, pkSeed, curLeaf, adrs,
        Pointer(NativeUInt(OutSig) + NativeUInt(offset)));
      if j < Par.D - 1 then
          ZModSlhXmssPkFromSign(Par, curLeaf,
            Pointer(NativeUInt(OutSig) + NativeUInt(offset)), @root[0], pkSeed,
            adrs, root);
      Inc(offset, xmssLen);
    end;
end;

{
 * Verify a hypertree signature against PK.root.
 *}
function ZModSlhHyperTreeVerify(const Par: TZModSlhParams; MsgDigest: PByte;
  HtSig, pkSeed: PByte; TreeIdx: UInt64; LeafIdx: Integer;
  pkRoot: PByte): Boolean;
var
  adrs: TZModSlhAdrs;
  node, nextNode: TZModSlhBuf32;
  curTree: UInt64;
  curLeaf, xmssLen, offset, j: Integer;
  sigPtr: PByte;
begin
  xmssLen := (Par.Hm + Par.WotsLen) * Par.N;
  curTree := TreeIdx;
  curLeaf := LeafIdx;
  offset := 0;

  ZModSlhAdrsSimple(adrs, 0, curTree, 0);
  ZModSlhXmssPkFromSign(Par, curLeaf, HtSig, MsgDigest, pkSeed, adrs, node);

  for j := 1 to Par.D - 1 do
    begin
      curLeaf := Integer(curTree and UInt64((1 shl Par.Hm) - 1));
      curTree := curTree shr Par.Hm;
      Inc(offset, xmssLen);
      sigPtr := Pointer(NativeUInt(HtSig) + NativeUInt(offset));
      ZModSlhAdrsSimple(adrs, j, curTree, 0);
      ZModSlhXmssPkFromSign(Par, curLeaf, sigPtr, @node[0], pkSeed, adrs,
        nextNode);
      CopyPtr(@nextNode[0], @node[0], NativeUInt(Par.N));
    end;

  Result := ZModConstTimeEq(@node[0], pkRoot, Par.N);
end;

{ ============================================================================ }
{ Top-level SLH-DSA key generation, signing and verification                  }
{ ============================================================================ }

{
 * Compute PK.root = XMSS root at layer d-1, tree 0, from the seeds.
 *}
procedure ZModSlhComputeRoot(const Par: TZModSlhParams; skSeed, pkSeed: PByte;
  out Root: TZModSlhBuf32);
var
  adrs: TZModSlhAdrs;
begin
  ZModSlhAdrsSimple(adrs, Par.D - 1, 0, 0);
  ZModSlhXmssNode(Par, skSeed, pkSeed, 0, Par.Hm, adrs, Root);
end;

{
 * Pure SLH-DSA signing (empty context) with an explicit n-byte opt_rand.
 * OutSig is allocated by this procedure and set to Par.SigLen bytes.
 *}
procedure ZModSlhSignInternal(const Par: TZModSlhParams; SkBlob: PByte;
  Msg: PByte; MsgLen: Integer; OptRand: PByte; out OutSig: TBytes);
var
  skSeed, skPrf, pkSeed, pkRoot, rPtr: PByte;
  digest: TZModSlhDigest;
  forsPk: TZModSlhBuf32;
  adrsF: TZModSlhAdrs;
  mdLen, treeBytes, leafBytes, hMinusHm, treeOff, leafOff: Integer;
  treeIdx, leafIdx: UInt64;
  forsOff, forsLen, htOff: Integer;
  sigPtr: PByte;
begin
  OutSig := nil;
  skSeed := SkBlob;
  skPrf := Pointer(NativeUInt(SkBlob) + NativeUInt(Par.N));
  pkSeed := Pointer(NativeUInt(SkBlob) + NativeUInt(2 * Par.N));
  pkRoot := Pointer(NativeUInt(SkBlob) + NativeUInt(3 * Par.N));

  SetLength(OutSig, Par.SigLen);
  sigPtr := @OutSig[0];

  { R = PRF_msg(SK.prf, opt_rand, M') }
  rPtr := sigPtr;
  ZModSlhPRFMsg(Par, skPrf, OptRand, Msg, MsgLen, rPtr);

  { H_msg(R, PK.seed, PK.root, M') }
  ZModSlhHMsg(Par, rPtr, pkSeed, pkRoot, Msg, MsgLen, @digest[0]);

  mdLen := (Par.K * Par.A + 7) div 8;
  hMinusHm := Par.H - Par.Hm;
  treeBytes := (hMinusHm + 7) div 8;
  leafBytes := (Par.Hm + 7) div 8;
  treeOff := mdLen;
  leafOff := mdLen + treeBytes;

  treeIdx := ZModSlhReadBE64(Pointer(NativeUInt(@digest[0]) + NativeUInt(treeOff)),
    treeBytes);
  if hMinusHm < 64 then
      treeIdx := treeIdx and (UInt64(UInt64(1) shl hMinusHm) - 1);
  leafIdx := ZModSlhReadBE64(Pointer(NativeUInt(@digest[0]) + NativeUInt(leafOff)),
    leafBytes);
  leafIdx := leafIdx and UInt64((1 shl Par.Hm) - 1);

  { FORS tree address: layer 0, tree = idx_tree, key pair = idx_leaf. }
  ZModSlhAdrsSimple(adrsF, 0, treeIdx, 3);
  ZModSlhAdrsSetKeyPair(adrsF, Integer(leafIdx));

  forsOff := Par.N;
  forsLen := Par.K * (Par.A + 1) * Par.N;
  ZModSlhForsSign(Par, @digest[0], skSeed, pkSeed, adrsF,
    Pointer(NativeUInt(sigPtr) + NativeUInt(forsOff)));
  ZModSlhForsPkFromSign(Par, Pointer(NativeUInt(sigPtr) + NativeUInt(forsOff)),
    @digest[0], pkSeed, adrsF, forsPk);

  htOff := forsOff + forsLen;
  ZModSlhHyperTreeSign(Par, @forsPk[0], skSeed, pkSeed, treeIdx,
    Integer(leafIdx), Pointer(NativeUInt(sigPtr) + NativeUInt(htOff)));
end;

{
 * Pure SLH-DSA verification (empty context).
 *}
function ZModSlhVerifyInternal(const Par: TZModSlhParams; PkBlob: PByte;
  Msg: PByte; MsgLen: Integer; Sig: PByte): Boolean;
var
  pkSeed, pkRoot, rPtr, forsPtr, htPtr: PByte;
  digest: TZModSlhDigest;
  forsPk: TZModSlhBuf32;
  adrsF: TZModSlhAdrs;
  mdLen, treeBytes, leafBytes, hMinusHm, treeOff, leafOff: Integer;
  treeIdx, leafIdx: UInt64;
  forsLen, htOff: Integer;
begin
  Result := False;
  pkSeed := PkBlob;
  pkRoot := Pointer(NativeUInt(PkBlob) + NativeUInt(Par.N));
  rPtr := Sig;
  ZModSlhHMsg(Par, rPtr, pkSeed, pkRoot, Msg, MsgLen, @digest[0]);

  mdLen := (Par.K * Par.A + 7) div 8;
  hMinusHm := Par.H - Par.Hm;
  treeBytes := (hMinusHm + 7) div 8;
  leafBytes := (Par.Hm + 7) div 8;
  treeOff := mdLen;
  leafOff := mdLen + treeBytes;

  treeIdx := ZModSlhReadBE64(Pointer(NativeUInt(@digest[0]) + NativeUInt(treeOff)),
    treeBytes);
  if hMinusHm < 64 then
      treeIdx := treeIdx and (UInt64(UInt64(1) shl hMinusHm) - 1);
  leafIdx := ZModSlhReadBE64(Pointer(NativeUInt(@digest[0]) + NativeUInt(leafOff)),
    leafBytes);
  leafIdx := leafIdx and UInt64((1 shl Par.Hm) - 1);

  ZModSlhAdrsSimple(adrsF, 0, treeIdx, 3);
  ZModSlhAdrsSetKeyPair(adrsF, Integer(leafIdx));

  forsPtr := Pointer(NativeUInt(Sig) + NativeUInt(Par.N));
  ZModSlhForsPkFromSign(Par, forsPtr, @digest[0], pkSeed, adrsF, forsPk);

  forsLen := Par.K * (Par.A + 1) * Par.N;
  htOff := Par.N + forsLen;
  htPtr := Pointer(NativeUInt(Sig) + NativeUInt(htOff));
  Result := ZModSlhHyperTreeVerify(Par, @forsPk[0], htPtr, pkSeed, treeIdx,
    Integer(leafIdx), pkRoot);
end;

{
 * Key generation from explicit 3n bytes of seed material.
 *}
procedure ZModSlhKeyGenSeedInternal(const Par: TZModSlhParams;
  SeedBuf: PByte; out Pk, Sk: TBytes);
var
  root: TZModSlhBuf32;
  skSeed, skPrf, pkSeed: PByte;
begin
  skSeed := SeedBuf;
  skPrf := Pointer(NativeUInt(SeedBuf) + NativeUInt(Par.N));
  pkSeed := Pointer(NativeUInt(SeedBuf) + NativeUInt(2 * Par.N));

  ZModSlhComputeRoot(Par, skSeed, pkSeed, root);

  SetLength(Pk, Par.PkLen);
  SetLength(Sk, Par.SkLen);
  CopyPtr(pkSeed, @Pk[0], NativeUInt(Par.N));
  CopyPtr(@root[0], @Pk[Par.N], NativeUInt(Par.N));
  CopyPtr(skSeed, @Sk[0], NativeUInt(Par.N));
  CopyPtr(skPrf, @Sk[Par.N], NativeUInt(Par.N));
  CopyPtr(pkSeed, @Sk[2 * Par.N], NativeUInt(Par.N));
  CopyPtr(@root[0], @Sk[3 * Par.N], NativeUInt(Par.N));
end;

{ ============================================================================ }
{ Public TModernCrypto SLH-DSA entry points                                   }
{ ============================================================================ }

class function TModernCrypto.SLHDSA_KeyGen(Alg: TCryptoAlgId;
  out PK, SK: TBytes): Boolean;
var
  par: TZModSlhParams;
  seeds: TBytes;
  skSeed, skPrf, pkSeed: TBytes;
begin
  PK := nil;
  SK := nil;
  Result := False;
  if not ZModSlhGetParams(Alg, par) then
      Exit;

  seeds := TModernCrypto.SecureRandom(3 * par.N);
  if Length(seeds) <> 3 * par.N then
      Exit;
  SetLength(skSeed, par.N);
  SetLength(skPrf, par.N);
  SetLength(pkSeed, par.N);
  CopyPtr(@seeds[0], @skSeed[0], NativeUInt(par.N));
  CopyPtr(@seeds[par.N], @skPrf[0], NativeUInt(par.N));
  CopyPtr(@seeds[2 * par.N], @pkSeed[0], NativeUInt(par.N));
  ZModSecureZero(@seeds[0], Length(seeds));
  Result := TModernCrypto.SLHDSA_KeyGen_Seed(Alg, skSeed, skPrf, pkSeed,
    PK, SK);
  ZModSecureZero(@skSeed[0], Length(skSeed));
  ZModSecureZero(@skPrf[0], Length(skPrf));
  ZModSecureZero(@pkSeed[0], Length(pkSeed));
end;

class function TModernCrypto.SLHDSA_KeyGen_Seed(Alg: TCryptoAlgId;
  const SKSeed, SKPrf, PKSeed: TBytes; out PK, SK: TBytes): Boolean;
var
  par: TZModSlhParams;
  seeds: TBytes;
begin
  PK := nil;
  SK := nil;
  Result := False;
  if not ZModSlhGetParams(Alg, par) then
      Exit;
  if (Length(SKSeed) <> par.N) or (Length(SKPrf) <> par.N) or
    (Length(PKSeed) <> par.N) then
      Exit;

  SetLength(seeds, 3 * par.N);
  CopyPtr(@SKSeed[0], @seeds[0], NativeUInt(par.N));
  CopyPtr(@SKPrf[0], @seeds[par.N], NativeUInt(par.N));
  CopyPtr(@PKSeed[0], @seeds[2 * par.N], NativeUInt(par.N));
  ZModSlhKeyGenSeedInternal(par, @seeds[0], PK, SK);
  ZModSecureZero(@seeds[0], Length(seeds));
  Result := (Length(PK) = par.PkLen) and (Length(SK) = par.SkLen);
end;

class function TModernCrypto.SLHDSA_Sign(Alg: TCryptoAlgId;
  const SK, Msg: TBytes; out Sig: TBytes): Boolean;
var
  par: TZModSlhParams;
  optRand: TBytes;
begin
  Sig := nil;
  Result := False;
  if not ZModSlhGetParams(Alg, par) then
      Exit;
  optRand := TModernCrypto.SecureRandom(par.N);
  if Length(optRand) <> par.N then
      Exit;
  Result := TModernCrypto.SLHDSA_Sign_Seed(Alg, SK, Msg, optRand, Sig);
  ZModSecureZero(@optRand[0], Length(optRand));
end;

class function TModernCrypto.SLHDSA_Sign_Seed(Alg: TCryptoAlgId;
  const SK, Msg, OptRand: TBytes; out Sig: TBytes): Boolean;
var
  par: TZModSlhParams;
  msgPtr, optPtr: PByte;
  optBuf: TBytes;
begin
  Sig := nil;
  Result := False;
  if not ZModSlhGetParams(Alg, par) then
      Exit;
  if Length(SK) <> par.SkLen then
      Exit;

  if Length(OptRand) = 0 then
    begin
      { FIPS 205 deterministic variant: opt_rand = PK.seed. }
      optPtr := @SK[2 * par.N];
    end
  else if Length(OptRand) = par.N then
    begin
      SetLength(optBuf, par.N);
      CopyPtr(@OptRand[0], @optBuf[0], NativeUInt(par.N));
      optPtr := @optBuf[0];
    end
  else
      Exit;

  if Length(Msg) > 0 then
      msgPtr := @Msg[0]
  else
      msgPtr := nil;

  ZModSlhSignInternal(par, @SK[0], msgPtr, Length(Msg), optPtr, Sig);
  if Length(optBuf) > 0 then
      ZModSecureZero(@optBuf[0], Length(optBuf));
  Result := Length(Sig) = par.SigLen;
end;

class function TModernCrypto.SLHDSA_Verify(Alg: TCryptoAlgId;
  const PK, Msg, Sig: TBytes): Boolean;
var
  par: TZModSlhParams;
  msgPtr: PByte;
begin
  Result := False;
  if not ZModSlhGetParams(Alg, par) then
      Exit;
  if (Length(PK) <> par.PkLen) or (Length(Sig) <> par.SigLen) then
      Exit;
  if Length(Msg) > 0 then
      msgPtr := @Msg[0]
  else
      msgPtr := nil;
  Result := ZModSlhVerifyInternal(par, @PK[0], msgPtr, Length(Msg),
    @Sig[0]);
end;
