{
 * ============================================================================
 * Z.Cipher.imp_ModernBase.inc
 *
 * Shared primitives for the modern cryptographic suite:
 *   - endian-safe load/store helpers and rotates
 *   - secure zeroisation and constant-time comparison
 *   - streaming SHA-256 / SHA-512 (FIPS 180-4)
 *   - HMAC-SHA256 / HMAC-SHA512, HKDF-SHA256, PBKDF2-HMAC-SHA256
 *   - Keccak-f[1600], SHA3-224/256/384/512, SHAKE128/256 (FIPS 202)
 *   - BLAKE2b (RFC 7693)
 *   - SM3 (GM/T 0004-2012)
 *
 * All contexts are plain records without dynamic memory so that callers
 * can clone them cheaply and no heap allocation happens on hot paths.
 * No global mutable state exists in this file.
 *
 * Conventions (project-wide): no Move / FillChar in unit code; use
 * CopyPtr / FillPtr.  All arithmetic that could overflow is performed on
 * unsigned 32/64-bit types and stored byte-wise, so alignment of caller
 * buffers never matters.
 * ============================================================================
 * }

{$IFDEF RangeCheck}{$R-}{$ENDIF}
{$IFDEF OverflowCheck}{$Q-}{$ENDIF}

{ ============================================================================ }
{ Section 1: small helpers                                                      }
{ ============================================================================ }

function ZModRol32(x: DWORD; n: Integer): DWORD; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  n := n and 31;
  if n = 0 then
      Result := x
  else
      Result := (x shl n) or (x shr (32 - n));
end;

function ZModRor32(x: DWORD; n: Integer): DWORD; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  n := n and 31;
  if n = 0 then
      Result := x
  else
      Result := (x shr n) or (x shl (32 - n));
end;

function ZModRol64(x: UInt64; n: Integer): UInt64; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  n := n and 63;
  if n = 0 then
      Result := x
  else
      Result := (x shl n) or (x shr (64 - n));
end;

function ZModRor64(x: UInt64; n: Integer): UInt64; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  n := n and 63;
  if n = 0 then
      Result := x
  else
      Result := (x shr n) or (x shl (64 - n));
end;

function ZModLoadLE32(p: PByte): DWORD; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  Result := DWORD(p[0]) or (DWORD(p[1]) shl 8) or (DWORD(p[2]) shl 16) or (DWORD(p[3]) shl 24);
end;

procedure ZModStoreLE32(p: PByte; v: DWORD); {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  p[0] := Byte(v);
  p[1] := Byte(v shr 8);
  p[2] := Byte(v shr 16);
  p[3] := Byte(v shr 24);
end;

function ZModLoadLE64(p: PByte): UInt64; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  Result := UInt64(p[0]) or (UInt64(p[1]) shl 8) or (UInt64(p[2]) shl 16) or (UInt64(p[3]) shl 24) or
    (UInt64(p[4]) shl 32) or (UInt64(p[5]) shl 40) or (UInt64(p[6]) shl 48) or (UInt64(p[7]) shl 56);
end;

procedure ZModStoreLE64(p: PByte; v: UInt64); {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  p[0] := Byte(v);
  p[1] := Byte(v shr 8);
  p[2] := Byte(v shr 16);
  p[3] := Byte(v shr 24);
  p[4] := Byte(v shr 32);
  p[5] := Byte(v shr 40);
  p[6] := Byte(v shr 48);
  p[7] := Byte(v shr 56);
end;

function ZModLoadBE32(p: PByte): DWORD; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  Result := (DWORD(p[0]) shl 24) or (DWORD(p[1]) shl 16) or (DWORD(p[2]) shl 8) or DWORD(p[3]);
end;

procedure ZModStoreBE32(p: PByte; v: DWORD); {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  p[0] := Byte(v shr 24);
  p[1] := Byte(v shr 16);
  p[2] := Byte(v shr 8);
  p[3] := Byte(v);
end;

function ZModLoadBE64(p: PByte): UInt64; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  Result := (UInt64(p[0]) shl 56) or (UInt64(p[1]) shl 48) or (UInt64(p[2]) shl 40) or (UInt64(p[3]) shl 32) or
    (UInt64(p[4]) shl 24) or (UInt64(p[5]) shl 16) or (UInt64(p[6]) shl 8) or UInt64(p[7]);
end;

procedure ZModStoreBE64(p: PByte; v: UInt64); {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  p[0] := Byte(v shr 56);
  p[1] := Byte(v shr 48);
  p[2] := Byte(v shr 40);
  p[3] := Byte(v shr 32);
  p[4] := Byte(v shr 24);
  p[5] := Byte(v shr 16);
  p[6] := Byte(v shr 8);
  p[7] := Byte(v);
end;

{
 * Securely wipe a buffer.  The byte loop is compiled without optimisation
 * so the writes cannot be elided as dead stores.
 *}
procedure ZModSecureZero(p: Pointer; Len: NativeInt);
{$IFDEF FPC}{$PUSH}{$OPTIMIZATION OFF}{$ENDIF FPC}
var
  q: PByte;
  i: NativeInt;
begin
  if (p = nil) or (Len <= 0) then
      Exit;
  q := PByte(p);
  for i := 0 to Len - 1 do
      q[i] := 0;
end;
{$IFDEF FPC}{$POP}{$ENDIF FPC}

{
 * Constant-time equality: loops over every byte regardless of where the
 * first mismatch occurs.
 *}
function ZModConstTimeEq(p1, p2: Pointer; Len: NativeInt): Boolean;
var
  a, b: PByte;
  diff: Byte;
  i: NativeInt;
begin
  if Len <= 0 then
      Exit(True);
  if (p1 = nil) or (p2 = nil) then
      Exit(False);
  a := PByte(p1);
  b := PByte(p2);
  diff := 0;
  for i := 0 to Len - 1 do
      diff := diff or (a[i] xor b[i]);
  Result := diff = 0;
end;

function ZModTBytesToPtr(const B: TBytes): PByte; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  if Length(B) = 0 then
      Result := nil
  else
      Result := @B[0];
end;

{ ============================================================================ }
{ Section 2: SHA-256 (FIPS 180-4)                                               }
{ ============================================================================ }

type
  TZModSha256Ctx = record
    H: array [0 .. 7] of DWORD;
    Buf: array [0 .. 63] of Byte;
    BufLen: Integer;
    TotalLen: UInt64; // message length in bytes
  end;

const
  ZModSha256K: array [0 .. 63] of DWORD = (
    $428A2F98, $71374491, $B5C0FBCF, $E9B5DBA5,
    $3956C25B, $59F111F1, $923F82A4, $AB1C5ED5,
    $D807AA98, $12835B01, $243185BE, $550C7DC3,
    $72BE5D74, $80DEB1FE, $9BDC06A7, $C19BF174,
    $E49B69C1, $EFBE4786, $0FC19DC6, $240CA1CC,
    $2DE92C6F, $4A7484AA, $5CB0A9DC, $76F988DA,
    $983E5152, $A831C66D, $B00327C8, $BF597FC7,
    $C6E00BF3, $D5A79147, $06CA6351, $14292967,
    $27B70A85, $2E1B2138, $4D2C6DFC, $53380D13,
    $650A7354, $766A0ABB, $81C2C92E, $92722C85,
    $A2BFE8A1, $A81A664B, $C24B8B70, $C76C51A3,
    $D192E819, $D6990624, $F40E3585, $106AA070,
    $19A4C116, $1E376C08, $2748774C, $34B0BCB5,
    $391C0CB3, $4ED8AA4A, $5B9CCA4F, $682E6FF3,
    $748F82EE, $78A5636F, $84C87814, $8CC70208,
    $90BEFFFA, $A4506CEB, $BEF9A3F7, $C67178F2);

const
  ZModSha256IV: array [0 .. 7] of DWORD = (
    $6A09E667, $BB67AE85, $3C6EF372, $A54FF53A,
    $510E527F, $9B05688C, $1F83D9AB, $5BE0CD19);

procedure ZModSha256Compress(var Ctx: TZModSha256Ctx; Block: PByte);
var
  w: array [0 .. 63] of DWORD;
  a, b, c, d, e, f, g, h, t1, t2, s0, s1: DWORD;
  i: Integer;
begin
  for i := 0 to 15 do
      w[i] := ZModLoadBE32(Block + i * 4);
  for i := 16 to 63 do
    begin
      s0 := ZModRor32(w[i - 15], 7) xor ZModRor32(w[i - 15], 18) xor (w[i - 15] shr 3);
      s1 := ZModRor32(w[i - 2], 17) xor ZModRor32(w[i - 2], 19) xor (w[i - 2] shr 10);
      w[i] := w[i - 16] + s0 + w[i - 7] + s1;
    end;

  a := Ctx.H[0];
  b := Ctx.H[1];
  c := Ctx.H[2];
  d := Ctx.H[3];
  e := Ctx.H[4];
  f := Ctx.H[5];
  g := Ctx.H[6];
  h := Ctx.H[7];

  for i := 0 to 63 do
    begin
      s1 := ZModRor32(e, 6) xor ZModRor32(e, 11) xor ZModRor32(e, 25);
      t1 := h + s1 + ((e and f) xor ((not e) and g)) + ZModSha256K[i] + w[i];
      s0 := ZModRor32(a, 2) xor ZModRor32(a, 13) xor ZModRor32(a, 22);
      t2 := s0 + ((a and b) xor (a and c) xor (b and c));
      h := g;
      g := f;
      f := e;
      e := d + t1;
      d := c;
      c := b;
      b := a;
      a := t1 + t2;
    end;

  Ctx.H[0] := Ctx.H[0] + a;
  Ctx.H[1] := Ctx.H[1] + b;
  Ctx.H[2] := Ctx.H[2] + c;
  Ctx.H[3] := Ctx.H[3] + d;
  Ctx.H[4] := Ctx.H[4] + e;
  Ctx.H[5] := Ctx.H[5] + f;
  Ctx.H[6] := Ctx.H[6] + g;
  Ctx.H[7] := Ctx.H[7] + h;
end;

procedure ZModSha256Init(var Ctx: TZModSha256Ctx);
var
  i: Integer;
begin
  for i := 0 to 7 do
      Ctx.H[i] := ZModSha256IV[i];
  Ctx.BufLen := 0;
  Ctx.TotalLen := 0;
  FillPtr(@Ctx.Buf[0], SizeOf(Ctx.Buf), 0);
end;

procedure ZModSha256Update(var Ctx: TZModSha256Ctx; Data: PByte; Len: NativeInt);
var
  take: NativeInt;
begin
  if (Data = nil) or (Len <= 0) then
      Exit;
  inc(Ctx.TotalLen, UInt64(Len));
  while Len > 0 do
    begin
      if (Ctx.BufLen = 0) and (Len >= 64) then
        begin
          ZModSha256Compress(Ctx, Data);
          inc(Data, 64);
          dec(Len, 64);
          Continue;
        end;
      take := 64 - Ctx.BufLen;
      if take > Len then
          take := Len;
      CopyPtr(Data, @Ctx.Buf[Ctx.BufLen], NativeUInt(take));
      inc(Ctx.BufLen, Integer(take));
      inc(Data, take);
      dec(Len, take);
      if Ctx.BufLen = 64 then
        begin
          ZModSha256Compress(Ctx, @Ctx.Buf[0]);
          Ctx.BufLen := 0;
        end;
    end;
end;

procedure ZModSha256Final(var Ctx: TZModSha256Ctx; out Digest: TSHA256Digest);
var
  bitLen: UInt64;
  pad: array [0 .. 127] of Byte;
  padLen: Integer;
  i: Integer;
begin
  bitLen := Ctx.TotalLen shl 3;
  FillPtr(@pad[0], SizeOf(pad), 0);
  pad[0] := $80;
  if Ctx.BufLen < 56 then
      padLen := 56 - Ctx.BufLen
  else
      padLen := 120 - Ctx.BufLen;
  ZModSha256Update(Ctx, @pad[0], padLen);
  ZModStoreBE64(@pad[0], bitLen);
  ZModSha256Update(Ctx, @pad[0], 8);
  for i := 0 to 7 do
      ZModStoreBE32(@Digest[i * 4], Ctx.H[i]);
  ZModSecureZero(@Ctx, SizeOf(Ctx));
end;

{ ============================================================================ }
{ Section 3: SHA-512 (FIPS 180-4)                                               }
{ ============================================================================ }

type
  TZModSha512Ctx = record
    H: array [0 .. 7] of UInt64;
    Buf: array [0 .. 127] of Byte;
    BufLen: Integer;
    TotalLo: UInt64;
    TotalHi: UInt64;
  end;

const
  ZModSha512K: array [0 .. 79] of UInt64 = (
    $428A2F98D728AE22, $7137449123EF65CD,
    $B5C0FBCFEC4D3B2F, $E9B5DBA58189DBBC,
    $3956C25BF348B538, $59F111F1B605D019,
    $923F82A4AF194F9B, $AB1C5ED5DA6D8118,
    $D807AA98A3030242, $12835B0145706FBE,
    $243185BE4EE4B28C, $550C7DC3D5FFB4E2,
    $72BE5D74F27B896F, $80DEB1FE3B1696B1,
    $9BDC06A725C71235, $C19BF174CF692694,
    $E49B69C19EF14AD2, $EFBE4786384F25E3,
    $0FC19DC68B8CD5B5, $240CA1CC77AC9C65,
    $2DE92C6F592B0275, $4A7484AA6EA6E483,
    $5CB0A9DCBD41FBD4, $76F988DA831153B5,
    $983E5152EE66DFAB, $A831C66D2DB43210,
    $B00327C898FB213F, $BF597FC7BEEF0EE4,
    $C6E00BF33DA88FC2, $D5A79147930AA725,
    $06CA6351E003826F, $142929670A0E6E70,
    $27B70A8546D22FFC, $2E1B21385C26C926,
    $4D2C6DFC5AC42AED, $53380D139D95B3DF,
    $650A73548BAF63DE, $766A0ABB3C77B2A8,
    $81C2C92E47EDAEE6, $92722C851482353B,
    $A2BFE8A14CF10364, $A81A664BBC423001,
    $C24B8B70D0F89791, $C76C51A30654BE30,
    $D192E819D6EF5218, $D69906245565A910,
    $F40E35855771202A, $106AA07032BBD1B8,
    $19A4C116B8D2D0C8, $1E376C085141AB53,
    $2748774CDF8EEB99, $34B0BCB5E19B48A8,
    $391C0CB3C5C95A63, $4ED8AA4AE3418ACB,
    $5B9CCA4F7763E373, $682E6FF3D6B2B8A3,
    $748F82EE5DEFB2FC, $78A5636F43172F60,
    $84C87814A1F0AB72, $8CC702081A6439EC,
    $90BEFFFA23631E28, $A4506CEBDE82BDE9,
    $BEF9A3F7B2C67915, $C67178F2E372532B,
    $CA273ECEEA26619C, $D186B8C721C0C207,
    $EADA7DD6CDE0EB1E, $F57D4F7FEE6ED178,
    $06F067AA72176FBA, $0A637DC5A2C898A6,
    $113F9804BEF90DAE, $1B710B35131C471B,
    $28DB77F523047D84, $32CAAB7B40C72493,
    $3C9EBE0A15C9BEBC, $431D67C49C100D4C,
    $4CC5D4BECB3E42B6, $597F299CFC657E2A,
    $5FCB6FAB3AD6FAEC, $6C44198C4A475817);

const
  ZModSha512IV: array [0 .. 7] of UInt64 = (
    $6A09E667F3BCC908, $BB67AE8584CAA73B,
    $3C6EF372FE94F82B, $A54FF53A5F1D36F1,
    $510E527FADE682D1, $9B05688C2B3E6C1F,
    $1F83D9ABFB41BD6B, $5BE0CD19137E2179);

procedure ZModSha512Compress(var Ctx: TZModSha512Ctx; Block: PByte);
var
  w: array [0 .. 79] of UInt64;
  a, b, c, d, e, f, g, h, t1, t2, s0, s1: UInt64;
  i: Integer;
begin
  for i := 0 to 15 do
      w[i] := ZModLoadBE64(Block + i * 8);
  for i := 16 to 79 do
    begin
      s0 := ZModRor64(w[i - 15], 1) xor ZModRor64(w[i - 15], 8) xor (w[i - 15] shr 7);
      s1 := ZModRor64(w[i - 2], 19) xor ZModRor64(w[i - 2], 61) xor (w[i - 2] shr 6);
      w[i] := w[i - 16] + s0 + w[i - 7] + s1;
    end;

  a := Ctx.H[0];
  b := Ctx.H[1];
  c := Ctx.H[2];
  d := Ctx.H[3];
  e := Ctx.H[4];
  f := Ctx.H[5];
  g := Ctx.H[6];
  h := Ctx.H[7];

  for i := 0 to 79 do
    begin
      s1 := ZModRor64(e, 14) xor ZModRor64(e, 18) xor ZModRor64(e, 41);
      t1 := h + s1 + ((e and f) xor ((not e) and g)) + ZModSha512K[i] + w[i];
      s0 := ZModRor64(a, 28) xor ZModRor64(a, 34) xor ZModRor64(a, 39);
      t2 := s0 + ((a and b) xor (a and c) xor (b and c));
      h := g;
      g := f;
      f := e;
      e := d + t1;
      d := c;
      c := b;
      b := a;
      a := t1 + t2;
    end;

  Ctx.H[0] := Ctx.H[0] + a;
  Ctx.H[1] := Ctx.H[1] + b;
  Ctx.H[2] := Ctx.H[2] + c;
  Ctx.H[3] := Ctx.H[3] + d;
  Ctx.H[4] := Ctx.H[4] + e;
  Ctx.H[5] := Ctx.H[5] + f;
  Ctx.H[6] := Ctx.H[6] + g;
  Ctx.H[7] := Ctx.H[7] + h;
end;

procedure ZModSha512Init(var Ctx: TZModSha512Ctx);
var
  i: Integer;
begin
  for i := 0 to 7 do
      Ctx.H[i] := ZModSha512IV[i];
  Ctx.BufLen := 0;
  Ctx.TotalLo := 0;
  Ctx.TotalHi := 0;
  FillPtr(@Ctx.Buf[0], SizeOf(Ctx.Buf), 0);
end;

procedure ZModSha512Update(var Ctx: TZModSha512Ctx; Data: PByte; Len: NativeInt);
var
  take: NativeInt;
  old: UInt64;
begin
  if (Data = nil) or (Len <= 0) then
      Exit;
  old := Ctx.TotalLo;
  inc(Ctx.TotalLo, UInt64(Len));
  if Ctx.TotalLo < old then
      inc(Ctx.TotalHi);
  while Len > 0 do
    begin
      if (Ctx.BufLen = 0) and (Len >= 128) then
        begin
          ZModSha512Compress(Ctx, Data);
          inc(Data, 128);
          dec(Len, 128);
          Continue;
        end;
      take := 128 - Ctx.BufLen;
      if take > Len then
          take := Len;
      CopyPtr(Data, @Ctx.Buf[Ctx.BufLen], NativeUInt(take));
      inc(Ctx.BufLen, Integer(take));
      inc(Data, take);
      dec(Len, take);
      if Ctx.BufLen = 128 then
        begin
          ZModSha512Compress(Ctx, @Ctx.Buf[0]);
          Ctx.BufLen := 0;
        end;
    end;
end;

procedure ZModSha512Final(var Ctx: TZModSha512Ctx; out Digest: TSHA512Digest);
var
  bitLo, bitHi: UInt64;
  pad: array [0 .. 255] of Byte;
  padLen: Integer;
  i: Integer;
begin
  bitLo := Ctx.TotalLo shl 3;
  bitHi := (Ctx.TotalHi shl 3) or (Ctx.TotalLo shr 61);
  FillPtr(@pad[0], SizeOf(pad), 0);
  pad[0] := $80;
  if Ctx.BufLen < 112 then
      padLen := 112 - Ctx.BufLen
  else
      padLen := 240 - Ctx.BufLen;
  ZModSha512Update(Ctx, @pad[0], padLen);
  ZModStoreBE64(@pad[0], bitHi);
  ZModStoreBE64(@pad[8], bitLo);
  ZModSha512Update(Ctx, @pad[0], 16);
  for i := 0 to 7 do
      ZModStoreBE64(@Digest[i * 8], Ctx.H[i]);
  ZModSecureZero(@Ctx, SizeOf(Ctx));
end;

{ ============================================================================ }
{ Section 4: HMAC-SHA256 / HMAC-SHA512, HKDF, PBKDF2                            }
{ ============================================================================ }

type
  TZModHmacSha256Ctx = record
    Inner, Outer: TZModSha256Ctx;
  end;

  TZModHmacSha512Ctx = record
    Inner, Outer: TZModSha512Ctx;
  end;

procedure ZModHmacSha256Init(var Ctx: TZModHmacSha256Ctx; Key: PByte; KeyLen: NativeInt);
var
  k: array [0 .. 63] of Byte;
  hk: TSHA256Digest;
  i: Integer;
  pad: array [0 .. 63] of Byte;
begin
  FillPtr(@k[0], SizeOf(k), 0);
  if KeyLen > 64 then
    begin
      ZModSha256Init(Ctx.Inner);
      ZModSha256Update(Ctx.Inner, Key, KeyLen);
      ZModSha256Final(Ctx.Inner, hk);
      CopyPtr(@hk[0], @k[0], 32);
    end
  else if (Key <> nil) and (KeyLen > 0) then
      CopyPtr(Key, @k[0], NativeUInt(KeyLen));

  for i := 0 to 63 do
      pad[i] := k[i] xor $36;
  ZModSha256Init(Ctx.Inner);
  ZModSha256Update(Ctx.Inner, @pad[0], 64);

  for i := 0 to 63 do
      pad[i] := k[i] xor $5C;
  ZModSha256Init(Ctx.Outer);
  ZModSha256Update(Ctx.Outer, @pad[0], 64);

  ZModSecureZero(@k[0], SizeOf(k));
  ZModSecureZero(@pad[0], SizeOf(pad));
  ZModSecureZero(@hk[0], SizeOf(hk));
end;

procedure ZModHmacSha256Update(var Ctx: TZModHmacSha256Ctx; Data: PByte; Len: NativeInt);
begin
  ZModSha256Update(Ctx.Inner, Data, Len);
end;

function ZModHmacSha256Final(var Ctx: TZModHmacSha256Ctx): TSHA256Digest;
var
  hk: TSHA256Digest;
begin
  ZModSha256Final(Ctx.Inner, hk);
  ZModSha256Update(Ctx.Outer, @hk[0], 32);
  ZModSha256Final(Ctx.Outer, Result);
  ZModSecureZero(@hk[0], SizeOf(hk));
  ZModSecureZero(@Ctx, SizeOf(Ctx));
end;

procedure ZModHmacSha512Init(var Ctx: TZModHmacSha512Ctx; Key: PByte; KeyLen: NativeInt);
var
  k: array [0 .. 127] of Byte;
  hk: TSHA512Digest;
  i: Integer;
  pad: array [0 .. 127] of Byte;
begin
  FillPtr(@k[0], SizeOf(k), 0);
  if KeyLen > 128 then
    begin
      ZModSha512Init(Ctx.Inner);
      ZModSha512Update(Ctx.Inner, Key, KeyLen);
      ZModSha512Final(Ctx.Inner, hk);
      CopyPtr(@hk[0], @k[0], 64);
    end
  else if (Key <> nil) and (KeyLen > 0) then
      CopyPtr(Key, @k[0], NativeUInt(KeyLen));

  for i := 0 to 127 do
      pad[i] := k[i] xor $36;
  ZModSha512Init(Ctx.Inner);
  ZModSha512Update(Ctx.Inner, @pad[0], 128);

  for i := 0 to 127 do
      pad[i] := k[i] xor $5C;
  ZModSha512Init(Ctx.Outer);
  ZModSha512Update(Ctx.Outer, @pad[0], 128);

  ZModSecureZero(@k[0], SizeOf(k));
  ZModSecureZero(@pad[0], SizeOf(pad));
  ZModSecureZero(@hk[0], SizeOf(hk));
end;

function ZModHmacSha512Final(var Ctx: TZModHmacSha512Ctx): TSHA512Digest;
var
  hk: TSHA512Digest;
begin
  ZModSha512Final(Ctx.Inner, hk);
  ZModSha512Update(Ctx.Outer, @hk[0], 64);
  ZModSha512Final(Ctx.Outer, Result);
  ZModSecureZero(@hk[0], SizeOf(hk));
  ZModSecureZero(@Ctx, SizeOf(Ctx));
end;

function ZModHMAC_SHA256_Ptr(Key: PByte; KeyLen: NativeInt; Data: PByte; DataLen: NativeInt): TSHA256Digest;
var
  ctx: TZModHmacSha256Ctx;
begin
  ZModHmacSha256Init(ctx, Key, KeyLen);
  ZModHmacSha256Update(ctx, Data, DataLen);
  Result := ZModHmacSha256Final(ctx);
end;

function ZModHMAC_SHA512_Ptr(Key: PByte; KeyLen: NativeInt; Data: PByte; DataLen: NativeInt): TSHA512Digest;
var
  ctx: TZModHmacSha512Ctx;
begin
  ZModHmacSha512Init(ctx, Key, KeyLen);
  ZModSha512Update(ctx.Inner, Data, DataLen);
  Result := ZModHmacSha512Final(ctx);
end;

function ZModHKDF_SHA256(const Salt, IKM, Info: TBytes; OutLen: Integer): TBytes;
var
  prk, t, msg: TBytes;
  saltZero: TSHA256Digest;
  saltPtr: PByte;
  saltLen: NativeInt;
  counter, okmPos, copyLen: Integer;
  d: TSHA256Digest;
  ctx: TZModHmacSha256Ctx;
begin
  Result := nil;
  if (OutLen < 0) or (OutLen > 255 * 32) then
      Exit;
  if OutLen = 0 then
    begin
      SetLength(Result, 0);
      Exit;
    end;

  if Length(Salt) = 0 then
    begin
      FillPtr(@saltZero[0], SizeOf(saltZero), 0);
      saltPtr := @saltZero[0];
      saltLen := 32;
    end
  else
    begin
      saltPtr := @Salt[0];
      saltLen := Length(Salt);
    end;

  SetLength(prk, 32);
  if Length(IKM) > 0 then
      d := ZModHMAC_SHA256_Ptr(saltPtr, saltLen, @IKM[0], Length(IKM))
  else
      d := ZModHMAC_SHA256_Ptr(saltPtr, saltLen, nil, 0);
  CopyPtr(@d[0], @prk[0], 32);
  ZModSecureZero(@d[0], SizeOf(d));

  SetLength(Result, OutLen);
  SetLength(t, 0);
  SetLength(msg, 0);
  okmPos := 0;
  counter := 1;
  while okmPos < OutLen do
    begin
      SetLength(msg, Length(t) + Length(Info) + 1);
      if Length(t) > 0 then
          CopyPtr(@t[0], @msg[0], Length(t));
      if Length(Info) > 0 then
          CopyPtr(@Info[0], @msg[Length(t)], Length(Info));
      msg[Length(msg) - 1] := Byte(counter);

      ZModHmacSha256Init(ctx, @prk[0], 32);
      ZModHmacSha256Update(ctx, @msg[0], Length(msg));
      d := ZModHmacSha256Final(ctx);
      SetLength(t, 32);
      CopyPtr(@d[0], @t[0], 32);

      copyLen := OutLen - okmPos;
      if copyLen > 32 then
          copyLen := 32;
      CopyPtr(@t[0], @Result[okmPos], copyLen);
      inc(okmPos, copyLen);
      inc(counter);
    end;

  ZModSecureZero(@d[0], SizeOf(d));
  if Length(prk) > 0 then
      ZModSecureZero(@prk[0], Length(prk));
  if Length(t) > 0 then
      ZModSecureZero(@t[0], Length(t));
  if Length(msg) > 0 then
      ZModSecureZero(@msg[0], Length(msg));
end;

function ZModPBKDF2_HMAC_SHA256(Password: PByte; PassLen: NativeInt; Salt: PByte; SaltLen: NativeInt; Iterations, OutLen: Integer): TBytes;
var
  baseCtx, ctx: TZModHmacSha256Ctx;
  u, acc: TSHA256Digest;
  blockIdx, i, j, blocks, copyLen, pos: Integer;
  saltBlock: TBytes;
  ctr: array [0 .. 3] of Byte;
begin
  Result := nil;
  if (OutLen <= 0) or (Iterations <= 0) then
      Exit;
  blocks := (OutLen + 31) div 32;
  SetLength(Result, OutLen);
  ZModHmacSha256Init(baseCtx, Password, PassLen);
  pos := 0;
  for blockIdx := 1 to blocks do
    begin
      SetLength(saltBlock, SaltLen + 4);
      if SaltLen > 0 then
          CopyPtr(Salt, @saltBlock[0], NativeUInt(SaltLen));
      ZModStoreBE32(@saltBlock[SaltLen], DWORD(blockIdx));

      ctx := baseCtx;
      ZModHmacSha256Update(ctx, @saltBlock[0], Length(saltBlock));
      u := ZModHmacSha256Final(ctx);
      acc := u;
      for i := 2 to Iterations do
        begin
          ctx := baseCtx;
          ZModHmacSha256Update(ctx, @u[0], 32);
          u := ZModHmacSha256Final(ctx);
          for j := 0 to 7 do
            begin
              // XOR the 32-byte block as eight DWORDs loaded big-endian
              ZModStoreBE32(@acc[j * 4], ZModLoadBE32(@acc[j * 4]) xor ZModLoadBE32(@u[j * 4]));
            end;
        end;
      copyLen := OutLen - pos;
      if copyLen > 32 then
          copyLen := 32;
      CopyPtr(@acc[0], @Result[pos], copyLen);
      inc(pos, copyLen);
    end;
  ZModSecureZero(@baseCtx, SizeOf(baseCtx));
  ZModSecureZero(@ctx, SizeOf(ctx));
  ZModSecureZero(@u[0], SizeOf(u));
  ZModSecureZero(@acc[0], SizeOf(acc));
end;

{ ============================================================================ }
{ Section 5: Keccak-f[1600], SHA3-224/256/384/512, SHAKE128/256                 }
{ ============================================================================ }

type
  TZModKeccakState = array [0 .. 24] of UInt64;
  TZModKeccakCtx = record
    State: TZModKeccakState;
    Rate: Integer; // bytes
    Pos: Integer;
    Squeezing: Boolean;
  end;

const
  ZModKeccakRC: array [0 .. 23] of UInt64 = (
    $0000000000000001, $0000000000008082, $800000000000808A, $8000000080008000,
    $000000000000808B, $0000000080000001, $8000000080008081, $8000000000008009,
    $000000000000008A, $0000000000000088, $0000000080008009, $000000008000000A,
    $000000008000808B, $800000000000008B, $8000000000008089, $8000000000008003,
    $8000000000008002, $8000000000000080, $000000000000800A, $800000008000000A,
    $8000000080008081, $8000000000008080, $0000000080000001, $8000000080008008);

  ZModKeccakRho: array [0 .. 24] of Integer = (
    0, 1, 62, 28, 27,
    36, 44, 6, 55, 20,
    3, 10, 43, 25, 39,
    41, 45, 15, 21, 8,
    18, 2, 61, 56, 14);

procedure ZModKeccakPermute(var State: TZModKeccakState);
var
  b: array [0 .. 24] of UInt64;
  c0, c1, c2, c3, c4: UInt64;
  d0, d1, d2, d3, d4: UInt64;
  round: Integer;
begin
  for round := 0 to 23 do
    begin
      { Theta: column parities and lane diffusion. }
      c0 := State[0] xor State[5] xor State[10] xor State[15] xor State[20];
      c1 := State[1] xor State[6] xor State[11] xor State[16] xor State[21];
      c2 := State[2] xor State[7] xor State[12] xor State[17] xor State[22];
      c3 := State[3] xor State[8] xor State[13] xor State[18] xor State[23];
      c4 := State[4] xor State[9] xor State[14] xor State[19] xor State[24];

      d0 := c4 xor ZModRol64(c1, 1);
      d1 := c0 xor ZModRol64(c2, 1);
      d2 := c1 xor ZModRol64(c3, 1);
      d3 := c2 xor ZModRol64(c4, 1);
      d4 := c3 xor ZModRol64(c0, 1);

      State[0] := State[0] xor d0;  State[1] := State[1] xor d1;
      State[2] := State[2] xor d2;  State[3] := State[3] xor d3;
      State[4] := State[4] xor d4;
      State[5] := State[5] xor d0;  State[6] := State[6] xor d1;
      State[7] := State[7] xor d2;  State[8] := State[8] xor d3;
      State[9] := State[9] xor d4;
      State[10] := State[10] xor d0; State[11] := State[11] xor d1;
      State[12] := State[12] xor d2; State[13] := State[13] xor d3;
      State[14] := State[14] xor d4;
      State[15] := State[15] xor d0; State[16] := State[16] xor d1;
      State[17] := State[17] xor d2; State[18] := State[18] xor d3;
      State[19] := State[19] xor d4;
      State[20] := State[20] xor d0; State[21] := State[21] xor d1;
      State[22] := State[22] xor d2; State[23] := State[23] xor d3;
      State[24] := State[24] xor d4;

      { Rho + Pi.  Rotation offsets are the FIPS 202 rho table. }
      b[0] := State[0];
      b[1] := ZModRol64(State[6], 44);
      b[2] := ZModRol64(State[12], 43);
      b[3] := ZModRol64(State[18], 21);
      b[4] := ZModRol64(State[24], 14);
      b[5] := ZModRol64(State[3], 28);
      b[6] := ZModRol64(State[9], 20);
      b[7] := ZModRol64(State[10], 3);
      b[8] := ZModRol64(State[16], 45);
      b[9] := ZModRol64(State[22], 61);
      b[10] := ZModRol64(State[1], 1);
      b[11] := ZModRol64(State[7], 6);
      b[12] := ZModRol64(State[13], 25);
      b[13] := ZModRol64(State[19], 8);
      b[14] := ZModRol64(State[20], 18);
      b[15] := ZModRol64(State[4], 27);
      b[16] := ZModRol64(State[5], 36);
      b[17] := ZModRol64(State[11], 10);
      b[18] := ZModRol64(State[17], 15);
      b[19] := ZModRol64(State[23], 56);
      b[20] := ZModRol64(State[2], 62);
      b[21] := ZModRol64(State[8], 55);
      b[22] := ZModRol64(State[14], 39);
      b[23] := ZModRol64(State[15], 41);
      b[24] := ZModRol64(State[21], 2);

      { Chi. }
      State[0] := b[0] xor ((not b[1]) and b[2]);
      State[1] := b[1] xor ((not b[2]) and b[3]);
      State[2] := b[2] xor ((not b[3]) and b[4]);
      State[3] := b[3] xor ((not b[4]) and b[0]);
      State[4] := b[4] xor ((not b[0]) and b[1]);

      State[5] := b[5] xor ((not b[6]) and b[7]);
      State[6] := b[6] xor ((not b[7]) and b[8]);
      State[7] := b[7] xor ((not b[8]) and b[9]);
      State[8] := b[8] xor ((not b[9]) and b[5]);
      State[9] := b[9] xor ((not b[5]) and b[6]);

      State[10] := b[10] xor ((not b[11]) and b[12]);
      State[11] := b[11] xor ((not b[12]) and b[13]);
      State[12] := b[12] xor ((not b[13]) and b[14]);
      State[13] := b[13] xor ((not b[14]) and b[10]);
      State[14] := b[14] xor ((not b[10]) and b[11]);

      State[15] := b[15] xor ((not b[16]) and b[17]);
      State[16] := b[16] xor ((not b[17]) and b[18]);
      State[17] := b[17] xor ((not b[18]) and b[19]);
      State[18] := b[18] xor ((not b[19]) and b[15]);
      State[19] := b[19] xor ((not b[15]) and b[16]);

      State[20] := b[20] xor ((not b[21]) and b[22]);
      State[21] := b[21] xor ((not b[22]) and b[23]);
      State[22] := b[22] xor ((not b[23]) and b[24]);
      State[23] := b[23] xor ((not b[24]) and b[20]);
      State[24] := b[24] xor ((not b[20]) and b[21]);

      { Iota. }
      State[0] := State[0] xor ZModKeccakRC[round];
    end;
end;

procedure ZModKeccakInit(var Ctx: TZModKeccakCtx; RateBytes: Integer);
var
  i: Integer;
begin
  Ctx.Rate := RateBytes;
  Ctx.Pos := 0;
  Ctx.Squeezing := False;
  for i := 0 to 24 do
      Ctx.State[i] := 0;
end;

procedure ZModKeccakAbsorbBlock(var Ctx: TZModKeccakCtx; p: PByte);
var
  i, lanes: Integer;
begin
  lanes := Ctx.Rate div 8;
  for i := 0 to lanes - 1 do
      Ctx.State[i] := Ctx.State[i] xor ZModLoadLE64(p + i * 8);
  ZModKeccakPermute(Ctx.State);
end;

procedure ZModKeccakAbsorb(var Ctx: TZModKeccakCtx; Data: PByte; Len: NativeInt);
var
  lane: Integer;
  sh: Integer;
begin
  if (Data = nil) or (Len <= 0) then
      Exit;

  { Finish a partial block.  Once Pos is lane-aligned, XOR 64-bit lanes
    instead of individual bytes (major speed-up for PQC hash calls). }
  if Ctx.Pos > 0 then
    begin
      while (Len > 0) and ((Ctx.Pos and 7) <> 0) and (Ctx.Pos < Ctx.Rate) do
        begin
          lane := Ctx.Pos shr 3;
          sh := (Ctx.Pos and 7) * 8;
          Ctx.State[lane] := Ctx.State[lane] xor (UInt64(Data^) shl sh);
          inc(Data);
          dec(Len);
          inc(Ctx.Pos);
        end;
      while (Len >= 8) and (Ctx.Pos + 8 <= Ctx.Rate) do
        begin
          lane := Ctx.Pos shr 3;
          Ctx.State[lane] := Ctx.State[lane] xor ZModLoadLE64(Data);
          inc(Data, 8);
          dec(Len, 8);
          inc(Ctx.Pos, 8);
        end;
      while (Len > 0) and (Ctx.Pos < Ctx.Rate) do
        begin
          lane := Ctx.Pos shr 3;
          sh := (Ctx.Pos and 7) * 8;
          Ctx.State[lane] := Ctx.State[lane] xor (UInt64(Data^) shl sh);
          inc(Data);
          dec(Len);
          inc(Ctx.Pos);
        end;
      if Ctx.Pos = Ctx.Rate then
        begin
          ZModKeccakPermute(Ctx.State);
          Ctx.Pos := 0;
        end;
    end;

  { Process full blocks directly. }
  while Len >= Ctx.Rate do
    begin
      ZModKeccakAbsorbBlock(Ctx, Data);
      inc(Data, Ctx.Rate);
      dec(Len, Ctx.Rate);
    end;

  { Absorb trailing full 64-bit lanes while rate allows. }
  while Len >= 8 do
    begin
      lane := Ctx.Pos shr 3;
      Ctx.State[lane] := Ctx.State[lane] xor ZModLoadLE64(Data);
      inc(Data, 8);
      dec(Len, 8);
      inc(Ctx.Pos, 8);
      if Ctx.Pos = Ctx.Rate then
        begin
          ZModKeccakPermute(Ctx.State);
          Ctx.Pos := 0;
        end;
    end;

  { Remaining tail bytes (Len < 8). }
  while Len > 0 do
    begin
      lane := Ctx.Pos shr 3;
      Ctx.State[lane] := Ctx.State[lane] xor
        (UInt64(Data^) shl ((Ctx.Pos and 7) * 8));
      inc(Data);
      dec(Len);
      inc(Ctx.Pos);
      if Ctx.Pos = Ctx.Rate then
        begin
          ZModKeccakPermute(Ctx.State);
          Ctx.Pos := 0;
        end;
    end;
end;

procedure ZModKeccakFinalize(var Ctx: TZModKeccakCtx; DomainSep: Byte);
var
  lane, sh: Integer;
begin
  lane := Ctx.Pos shr 3;
  sh := (Ctx.Pos and 7) * 8;
  Ctx.State[lane] := Ctx.State[lane] xor (UInt64(DomainSep) shl sh);
  lane := (Ctx.Rate - 1) shr 3;
  sh := ((Ctx.Rate - 1) and 7) * 8;
  Ctx.State[lane] := Ctx.State[lane] xor (UInt64($80) shl sh);
  ZModKeccakPermute(Ctx.State);
  Ctx.Pos := 0;
  Ctx.Squeezing := True;
end;

procedure ZModKeccakSqueeze(var Ctx: TZModKeccakCtx; OutBuf: PByte; Len: NativeInt);
begin
  if (OutBuf = nil) or (Len <= 0) then
      Exit;
  while Len > 0 do
    begin
      if Ctx.Pos = Ctx.Rate then
        begin
          ZModKeccakPermute(Ctx.State);
          Ctx.Pos := 0;
        end;
      { Emit full 64-bit lanes when the byte cursor is lane-aligned. }
      if (Ctx.Pos and 7) = 0 then
        begin
          while (Len >= 8) and (Ctx.Pos < Ctx.Rate) do
            begin
              ZModStoreLE64(OutBuf, Ctx.State[Ctx.Pos shr 3]);
              inc(OutBuf, 8);
              dec(Len, 8);
              inc(Ctx.Pos, 8);
            end;
        end;
      { Byte-wise fallback for an unaligned cursor or a short tail. }
      while (Len > 0) and (Ctx.Pos < Ctx.Rate) do
        begin
          OutBuf^ := Byte(Ctx.State[Ctx.Pos shr 3] shr ((Ctx.Pos and 7) * 8));
          inc(OutBuf);
          dec(Len);
          inc(Ctx.Pos);
        end;
      if Ctx.Pos = Ctx.Rate then
        begin
          ZModKeccakPermute(Ctx.State);
          Ctx.Pos := 0;
        end;
    end;
end;

procedure ZModSHA3_Hash(RateBytes, OutLen: Integer; DomainSep: Byte; Data: PByte; Len: NativeInt; OutBuf: PByte);
var
  ctx: TZModKeccakCtx;
begin
  ZModKeccakInit(ctx, RateBytes);
  ZModKeccakAbsorb(ctx, Data, Len);
  ZModKeccakFinalize(ctx, DomainSep);
  ZModKeccakSqueeze(ctx, OutBuf, OutLen);
  ZModSecureZero(@ctx, SizeOf(ctx));
end;

{ ============================================================================ }
{ Section 6: BLAKE2b (RFC 7693)                                                 }
{ ============================================================================ }

type
  TZModBlake2bCtx = record
    h: array [0 .. 7] of UInt64;
    t: array [0 .. 1] of UInt64;
    buf: array [0 .. 127] of Byte;
    bufLen: Integer;
    outLen: Integer;
  end;

const
  ZModBlake2bSigma: array [0 .. 9, 0 .. 15] of Byte = (
    (0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15),
    (14, 10, 4, 8, 9, 15, 13, 6, 1, 12, 0, 2, 11, 7, 5, 3),
    (11, 8, 12, 0, 5, 2, 15, 13, 10, 14, 3, 6, 7, 1, 9, 4),
    (7, 9, 3, 1, 13, 12, 11, 14, 2, 6, 5, 10, 4, 0, 15, 8),
    (9, 0, 5, 7, 2, 4, 10, 15, 14, 1, 11, 12, 6, 8, 3, 13),
    (2, 12, 6, 10, 0, 11, 8, 3, 4, 13, 7, 5, 15, 14, 1, 9),
    (12, 5, 1, 15, 14, 13, 4, 10, 0, 7, 6, 3, 9, 2, 8, 11),
    (13, 11, 7, 14, 12, 1, 3, 9, 5, 0, 15, 4, 8, 6, 2, 10),
    (6, 15, 14, 9, 11, 3, 0, 8, 12, 2, 13, 7, 1, 4, 10, 5),
    (10, 2, 8, 4, 7, 6, 1, 5, 15, 11, 9, 14, 3, 12, 13, 0));

procedure ZModBlake2bCompress(var Ctx: TZModBlake2bCtx; Block: PByte; Last: Boolean);
var
  v: array [0 .. 15] of UInt64;
  m: array [0 .. 15] of UInt64;
  i, round, s: Integer;

  procedure G(a, b, c, d: Integer; x, y: UInt64);
  begin
    v[a] := v[a] + v[b] + x;
    v[d] := ZModRor64(v[d] xor v[a], 32);
    v[c] := v[c] + v[d];
    v[b] := ZModRor64(v[b] xor v[c], 24);
    v[a] := v[a] + v[b] + y;
    v[d] := ZModRor64(v[d] xor v[a], 16);
    v[c] := v[c] + v[d];
    v[b] := ZModRor64(v[b] xor v[c], 63);
  end;

begin
  for i := 0 to 7 do
    begin
      v[i] := Ctx.h[i];
      v[i + 8] := ZModSha512IV[i];
    end;
  v[12] := v[12] xor Ctx.t[0];
  v[13] := v[13] xor Ctx.t[1];
  if Last then
      v[14] := not v[14];
  for i := 0 to 15 do
      m[i] := ZModLoadLE64(Block + i * 8);

  for round := 0 to 11 do
    begin
      if round < 10 then
          s := round
      else
          s := round - 10;
      G(0, 4, 8, 12, m[ZModBlake2bSigma[s][0]], m[ZModBlake2bSigma[s][1]]);
      G(1, 5, 9, 13, m[ZModBlake2bSigma[s][2]], m[ZModBlake2bSigma[s][3]]);
      G(2, 6, 10, 14, m[ZModBlake2bSigma[s][4]], m[ZModBlake2bSigma[s][5]]);
      G(3, 7, 11, 15, m[ZModBlake2bSigma[s][6]], m[ZModBlake2bSigma[s][7]]);
      G(0, 5, 10, 15, m[ZModBlake2bSigma[s][8]], m[ZModBlake2bSigma[s][9]]);
      G(1, 6, 11, 12, m[ZModBlake2bSigma[s][10]], m[ZModBlake2bSigma[s][11]]);
      G(2, 7, 8, 13, m[ZModBlake2bSigma[s][12]], m[ZModBlake2bSigma[s][13]]);
      G(3, 4, 9, 14, m[ZModBlake2bSigma[s][14]], m[ZModBlake2bSigma[s][15]]);
    end;

  for i := 0 to 7 do
      Ctx.h[i] := Ctx.h[i] xor v[i] xor v[i + 8];
end;

procedure ZModBlake2bInit(var Ctx: TZModBlake2bCtx; OutLen: Integer; Key: PByte; KeyLen: Integer);
var
  i: Integer;
begin
  FillPtr(@Ctx, SizeOf(Ctx), 0);
  for i := 0 to 7 do
      Ctx.h[i] := ZModSha512IV[i];
  Ctx.h[0] := Ctx.h[0] xor UInt64($01010000) xor (UInt64(KeyLen) shl 8) xor UInt64(OutLen);
  Ctx.outLen := OutLen;
  Ctx.bufLen := 0;
  if KeyLen > 0 then
    begin
      CopyPtr(Key, @Ctx.buf[0], NativeUInt(KeyLen));
      FillPtr(@Ctx.buf[KeyLen], 128 - KeyLen, 0);
      inc(Ctx.t[0], 128);
      ZModBlake2bCompress(Ctx, @Ctx.buf[0], False);
      FillPtr(@Ctx.buf[0], 128, 0);
      Ctx.bufLen := 0;
    end;
end;

procedure ZModBlake2bUpdate(var Ctx: TZModBlake2bCtx; Data: PByte; Len: NativeInt);
var
  take: NativeInt;
  old: UInt64;
begin
  if (Data = nil) or (Len <= 0) then
      Exit;
  while Len > 0 do
    begin
      if Ctx.bufLen = 128 then
        begin
          old := Ctx.t[0];
          inc(Ctx.t[0], 128);
          if Ctx.t[0] < old then
              inc(Ctx.t[1]);
          ZModBlake2bCompress(Ctx, @Ctx.buf[0], False);
          Ctx.bufLen := 0;
        end;
      take := 128 - Ctx.bufLen;
      if take > Len then
          take := Len;
      CopyPtr(Data, @Ctx.buf[Ctx.bufLen], NativeUInt(take));
      inc(Ctx.bufLen, Integer(take));
      inc(Data, take);
      dec(Len, take);
    end;
end;

procedure ZModBlake2bFinal(var Ctx: TZModBlake2bCtx; OutBuf: PByte; OutLen: Integer);
var
  old: UInt64;
  i: Integer;
  full: array [0 .. 63] of Byte;
begin
  old := Ctx.t[0];
  inc(Ctx.t[0], UInt64(Ctx.bufLen));
  if Ctx.t[0] < old then
      inc(Ctx.t[1]);
  if Ctx.bufLen < 128 then
      FillPtr(@Ctx.buf[Ctx.bufLen], 128 - Ctx.bufLen, 0);
  ZModBlake2bCompress(Ctx, @Ctx.buf[0], True);
  for i := 0 to 7 do
      ZModStoreLE64(@full[i * 8], Ctx.h[i]);
  CopyPtr(@full[0], OutBuf, OutLen);
  ZModSecureZero(@full[0], SizeOf(full));
  ZModSecureZero(@Ctx, SizeOf(Ctx));
end;

{ ============================================================================ }
{ Section 7: SM3 (GM/T 0004-2012)                                               }
{ ============================================================================ }

type
  TZModSm3Ctx = record
    V: array [0 .. 7] of DWORD;
    Buf: array [0 .. 63] of Byte;
    BufLen: Integer;
    TotalLen: UInt64;
  end;

const
  ZModSm3IV: array [0 .. 7] of DWORD = (
    $7380166F, $4914B2B9, $172442D7, $DA8A0600,
    $A96F30BC, $163138AA, $E38DEE4D, $B0FB0E4E);

function ZModSm3P0(x: DWORD): DWORD; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  Result := x xor ZModRol32(x, 9) xor ZModRol32(x, 17);
end;

function ZModSm3P1(x: DWORD): DWORD; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  Result := x xor ZModRol32(x, 15) xor ZModRol32(x, 23);
end;

procedure ZModSm3Compress(var Ctx: TZModSm3Ctx; Block: PByte);
var
  w: array [0 .. 67] of DWORD;
  w1: array [0 .. 63] of DWORD;
  a, b, c, d, e, f, g, h: DWORD;
  ss1, ss2, tt1, tt2, tj: DWORD;
  j: Integer;
begin
  for j := 0 to 15 do
      w[j] := ZModLoadBE32(Block + j * 4);
  for j := 16 to 67 do
      w[j] := ZModSm3P1(w[j - 16] xor w[j - 9] xor ZModRol32(w[j - 3], 15)) xor ZModRol32(w[j - 13], 7) xor w[j - 6];
  for j := 0 to 63 do
      w1[j] := w[j] xor w[j + 4];

  a := Ctx.V[0];
  b := Ctx.V[1];
  c := Ctx.V[2];
  d := Ctx.V[3];
  e := Ctx.V[4];
  f := Ctx.V[5];
  g := Ctx.V[6];
  h := Ctx.V[7];

  for j := 0 to 63 do
    begin
      if j < 16 then
          tj := $79CC4519
      else
          tj := $7A879D8A;
      ss1 := ZModRol32(ZModRol32(a, 12) + e + ZModRol32(tj, j mod 32), 7);
      ss2 := ss1 xor ZModRol32(a, 12);
      if j < 16 then
        begin
          tt1 := (a xor b xor c) + d + ss2 + w1[j];
          tt2 := (e xor f xor g) + h + ss1 + w[j];
        end
      else
        begin
          tt1 := ((a and b) or (a and c) or (b and c)) + d + ss2 + w1[j];
          tt2 := ((e and f) or ((not e) and g)) + h + ss1 + w[j];
        end;
      d := c;
      c := ZModRol32(b, 9);
      b := a;
      a := tt1;
      h := g;
      g := ZModRol32(f, 19);
      f := e;
      e := ZModSm3P0(tt2);
    end;

  Ctx.V[0] := Ctx.V[0] xor a;
  Ctx.V[1] := Ctx.V[1] xor b;
  Ctx.V[2] := Ctx.V[2] xor c;
  Ctx.V[3] := Ctx.V[3] xor d;
  Ctx.V[4] := Ctx.V[4] xor e;
  Ctx.V[5] := Ctx.V[5] xor f;
  Ctx.V[6] := Ctx.V[6] xor g;
  Ctx.V[7] := Ctx.V[7] xor h;
end;

procedure ZModSm3Init(var Ctx: TZModSm3Ctx);
var
  i: Integer;
begin
  for i := 0 to 7 do
      Ctx.V[i] := ZModSm3IV[i];
  Ctx.BufLen := 0;
  Ctx.TotalLen := 0;
  FillPtr(@Ctx.Buf[0], SizeOf(Ctx.Buf), 0);
end;

procedure ZModSm3Update(var Ctx: TZModSm3Ctx; Data: PByte; Len: NativeInt);
var
  take: NativeInt;
begin
  if (Data = nil) or (Len <= 0) then
      Exit;
  inc(Ctx.TotalLen, UInt64(Len));
  while Len > 0 do
    begin
      if (Ctx.BufLen = 0) and (Len >= 64) then
        begin
          ZModSm3Compress(Ctx, Data);
          inc(Data, 64);
          dec(Len, 64);
          Continue;
        end;
      take := 64 - Ctx.BufLen;
      if take > Len then
          take := Len;
      CopyPtr(Data, @Ctx.Buf[Ctx.BufLen], NativeUInt(take));
      inc(Ctx.BufLen, Integer(take));
      inc(Data, take);
      dec(Len, take);
      if Ctx.BufLen = 64 then
        begin
          ZModSm3Compress(Ctx, @Ctx.Buf[0]);
          Ctx.BufLen := 0;
        end;
    end;
end;

type
  TZModSm3Digest = array [0 .. 31] of Byte;

procedure ZModSm3Final(var Ctx: TZModSm3Ctx; out Digest: TZModSm3Digest);
var
  bitLen: UInt64;
  pad: array [0 .. 127] of Byte;
  padLen, i: Integer;
begin
  bitLen := Ctx.TotalLen shl 3;
  FillPtr(@pad[0], SizeOf(pad), 0);
  pad[0] := $80;
  if Ctx.BufLen < 56 then
      padLen := 56 - Ctx.BufLen
  else
      padLen := 120 - Ctx.BufLen;
  ZModSm3Update(Ctx, @pad[0], padLen);
  ZModStoreBE64(@pad[0], bitLen);
  ZModSm3Update(Ctx, @pad[0], 8);
  for i := 0 to 7 do
      ZModStoreBE32(@Digest[i * 4], Ctx.V[i]);
  ZModSecureZero(@Ctx, SizeOf(Ctx));
end;

{ ============================================================================ }
{ Section 8: TModernCrypto hash wrappers                                        }
{ ============================================================================ }

class function TModernCrypto.SHA256(const Data: TBytes): TBytes;
var
  ctx: TZModSha256Ctx;
  d: TSHA256Digest;
begin
  ZModSha256Init(ctx);
  if Length(Data) > 0 then
      ZModSha256Update(ctx, @Data[0], Length(Data));
  ZModSha256Final(ctx, d);
  SetLength(Result, 32);
  CopyPtr(@d[0], @Result[0], 32);
end;

class function TModernCrypto.SHA512(const Data: TBytes): TBytes;
var
  ctx: TZModSha512Ctx;
  d: TSHA512Digest;
begin
  ZModSha512Init(ctx);
  if Length(Data) > 0 then
      ZModSha512Update(ctx, @Data[0], Length(Data));
  ZModSha512Final(ctx, d);
  SetLength(Result, 64);
  CopyPtr(@d[0], @Result[0], 64);
end;

class function TModernCrypto.SHA3_224(const Data: TBytes): TBytes;
begin
  SetLength(Result, 28);
  if Length(Data) > 0 then
      ZModSHA3_Hash(144, 28, $06, @Data[0], Length(Data), @Result[0])
  else
      ZModSHA3_Hash(144, 28, $06, nil, 0, @Result[0]);
end;

class function TModernCrypto.SHA3_256(const Data: TBytes): TBytes;
begin
  SetLength(Result, 32);
  if Length(Data) > 0 then
      ZModSHA3_Hash(136, 32, $06, @Data[0], Length(Data), @Result[0])
  else
      ZModSHA3_Hash(136, 32, $06, nil, 0, @Result[0]);
end;

class function TModernCrypto.SHA3_384(const Data: TBytes): TBytes;
begin
  SetLength(Result, 48);
  if Length(Data) > 0 then
      ZModSHA3_Hash(104, 48, $06, @Data[0], Length(Data), @Result[0])
  else
      ZModSHA3_Hash(104, 48, $06, nil, 0, @Result[0]);
end;

class function TModernCrypto.SHA3_512(const Data: TBytes): TBytes;
begin
  SetLength(Result, 64);
  if Length(Data) > 0 then
      ZModSHA3_Hash(72, 64, $06, @Data[0], Length(Data), @Result[0])
  else
      ZModSHA3_Hash(72, 64, $06, nil, 0, @Result[0]);
end;

class function TModernCrypto.SHAKE128(const Data: TBytes; OutLen: Integer): TBytes;
var
  ctx: TZModKeccakCtx;
begin
  Result := nil;
  if OutLen < 0 then
      Exit;
  SetLength(Result, OutLen);
  if OutLen = 0 then
      Exit;
  ZModKeccakInit(ctx, 168);
  if Length(Data) > 0 then
      ZModKeccakAbsorb(ctx, @Data[0], Length(Data));
  ZModKeccakFinalize(ctx, $1F);
  ZModKeccakSqueeze(ctx, @Result[0], OutLen);
  ZModSecureZero(@ctx, SizeOf(ctx));
end;

class function TModernCrypto.SHAKE256(const Data: TBytes; OutLen: Integer): TBytes;
var
  ctx: TZModKeccakCtx;
begin
  Result := nil;
  if OutLen < 0 then
      Exit;
  SetLength(Result, OutLen);
  if OutLen = 0 then
      Exit;
  ZModKeccakInit(ctx, 136);
  if Length(Data) > 0 then
      ZModKeccakAbsorb(ctx, @Data[0], Length(Data));
  ZModKeccakFinalize(ctx, $1F);
  ZModKeccakSqueeze(ctx, @Result[0], OutLen);
  ZModSecureZero(@ctx, SizeOf(ctx));
end;

class function TModernCrypto.BLAKE2b(const Data: TBytes; OutLen: Integer; const Key: TBytes): TBytes;
var
  ctx: TZModBlake2bCtx;
begin
  Result := nil;
  if (OutLen <= 0) or (OutLen > 64) or (Length(Key) > 64) then
      Exit;
  ZModBlake2bInit(ctx, OutLen, ZModTbytesToPtr(Key), Length(Key));
  if Length(Data) > 0 then
      ZModBlake2bUpdate(ctx, @Data[0], Length(Data));
  SetLength(Result, OutLen);
  ZModBlake2bFinal(ctx, @Result[0], OutLen);
end;

class function TModernCrypto.SM3(const Data: TBytes): TBytes;
var
  ctx: TZModSm3Ctx;
  d: TZModSm3Digest;
begin
  ZModSm3Init(ctx);
  if Length(Data) > 0 then
      ZModSm3Update(ctx, @Data[0], Length(Data));
  ZModSm3Final(ctx, d);
  SetLength(Result, 32);
  CopyPtr(@d[0], @Result[0], 32);
end;

class function TModernCrypto.HMAC_SHA256(const Key, Data: TBytes): TBytes;
var
  d: TSHA256Digest;
begin
  if Length(Data) > 0 then
      d := ZModHMAC_SHA256_Ptr(ZModTbytesToPtr(Key), Length(Key), @Data[0], Length(Data))
  else
      d := ZModHMAC_SHA256_Ptr(ZModTbytesToPtr(Key), Length(Key), nil, 0);
  SetLength(Result, 32);
  CopyPtr(@d[0], @Result[0], 32);
end;

class function TModernCrypto.HMAC_SHA512(const Key, Data: TBytes): TBytes;
var
  d: TSHA512Digest;
begin
  if Length(Data) > 0 then
      d := ZModHMAC_SHA512_Ptr(ZModTbytesToPtr(Key), Length(Key), @Data[0], Length(Data))
  else
      d := ZModHMAC_SHA512_Ptr(ZModTbytesToPtr(Key), Length(Key), nil, 0);
  SetLength(Result, 64);
  CopyPtr(@d[0], @Result[0], 64);
end;

class function TModernCrypto.HKDF_SHA256(const Salt, IKM, Info: TBytes; OutLen: Integer): TBytes;
begin
  Result := ZModHKDF_SHA256(Salt, IKM, Info, OutLen);
end;

class function TModernCrypto.PBKDF2_HMAC_SHA256(const Password, Salt: TBytes; Iterations, OutLen: Integer): TBytes;
begin
  Result := ZModPBKDF2_HMAC_SHA256(ZModTbytesToPtr(Password), Length(Password), ZModTbytesToPtr(Salt), Length(Salt), Iterations, OutLen);
end;

{$IFDEF MSWINDOWS}
{
 * SystemFunction036 is the documented RtlGenRandom entry point exported
 * by advapi32.dll on every supported Windows version (XP and later).  It
 * is declared directly so this unit does not need the Windows unit and
 * stays compatible with both FPC and Delphi.
 *}
function ZModRtlGenRandom(RandomBuffer: Pointer; RandomBufferLength: DWORD): ByteBool; stdcall;
  external 'advapi32.dll' name 'SystemFunction036';
{$ENDIF MSWINDOWS}

class function TModernCrypto.SecureRandom(ByteCount: Integer): TBytes;
{$IFNDEF MSWINDOWS}
var
  f: File;
  got: Integer;
  pos: Integer;
{$ENDIF MSWINDOWS}
begin
  Result := nil;
  if ByteCount <= 0 then
      Exit;
  SetLength(Result, ByteCount);
{$IFDEF MSWINDOWS}
  if not ZModRtlGenRandom(@Result[0], DWORD(ByteCount)) then
      raise Exception.Create('Z.Cipher: SecureRandom failed (RtlGenRandom)');
{$ELSE}
  AssignFile(f, '/dev/urandom');
  FileMode := 0;
  Reset(f, 1);
  try
    pos := 0;
    while pos < ByteCount do
      begin
        got := 0;
        BlockRead(f, Result[pos], ByteCount - pos, got);
        if got <= 0 then
            raise Exception.Create('Z.Cipher: SecureRandom failed (/dev/urandom)');
        inc(pos, got);
      end;
  finally
    CloseFile(f);
  end;
{$ENDIF MSWINDOWS}
end;

{$IFDEF RangeCheck}{$R+}{$ENDIF}
{$IFDEF OverflowCheck}{$Q+}{$ENDIF}