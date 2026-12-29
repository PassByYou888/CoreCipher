{
 * ============================================================================
 * Z.Cipher.imp_ModernCurve.inc
 *
 * Curve25519 family (RFC 7748 / RFC 8032):
 *   - X25519 scalar multiplication (Montgomery ladder)
 *   - Ed25519 key derivation, signing and verification (twisted Edwards
 *     curve -x^2 + y^2 = 1 + d*x^2*y^2 with extended coordinates)
 *
 * Field and scalar arithmetic use the 256-bit Montgomery helpers from
 * Z.Cipher.imp_ModernBigNum.inc.  All internal coordinates are kept in
 * Montgomery form; only wire encodings are converted to/from normal form.
 * ============================================================================
 *}

const
  CZModP25519Hex = '7FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFED';
  CZModL25519Hex = '1000000000000000000000000000000014DEF9DEA2F79CD65812631A5CF5D3ED';
  CZModEdPminus2Hex = '7FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEB';
  CZModEdSqrtExpHex = '0FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFE';
  CZModEdSqrtM1Hex = '2B8324804FC1DF0B2B4D00993DFBD7A72F431806AD2FE478C4EE1B274A0EA0B0';
  CZModEdDHex = '52036CEE2B6FFE738CC740797779E89800700A4D4141D8AB75EB4DCA135978A3';
  CZModEdD2Hex = '2406D9DC56DFFCE7198E80F2EEF3D13000E0149A8283B156EBD69B9426B2F159';
  CZModEdBxHex = '216936D3CD6E53FEC0A4E231FDD6DC5C692CC7609525A7B2C9562D608F25D51A';
  CZModEdByHex = '6666666666666666666666666666666666666666666666666666666666666658';

{ ============================================================================ }
{ Section 1: X25519 (RFC 7748)                                                 }
{ ============================================================================ }

class function TModernCrypto.X25519(const Scalar, UCoord: TBytes): TBytes;
var
  ctx: TZModMontCtx;
  k: array [0 .. 31] of Byte;
  uBytes: array [0 .. 31] of Byte;
  x1, x2, z2, x3, z3, a24, one, zero: TZModBN256;
  a, aa, b, bb, e, c, d, da, cb, t1, t2: TZModBN256;
  t: Integer;
  kt, swap: DWORD;
  res, zInv: TZModBN256;
begin
  Result := nil;
  if (Length(Scalar) <> 32) or (Length(UCoord) <> 32) then
    Exit;
  CopyPtr(@Scalar[0], @k[0], 32);
  { Scalar clamping per RFC 7748 section 5 }
  k[0] := k[0] and 248;
  k[31] := (k[31] and 127) or 64;
  CopyPtr(@UCoord[0], @uBytes[0], 32);
  uBytes[31] := uBytes[31] and 127;

  ZModMontInit(ctx, ZModBNFromHexBE(CZModP25519Hex));
  x1 := ZModBNFromBytesLE(@uBytes[0]);
  if ZModBNCmp(x1, ctx.M) >= 0 then
    x1 := ZModBNSubMod(ctx.M, x1, ctx.M);
  x1 := ZModBNToMont(ctx, x1);
  one := ZModBNToMont(ctx, ZModBNFromU64(1));
  zero := ZModBNZero;
  a24 := ZModBNToMont(ctx, ZModBNFromU64(121665));
  x2 := one;
  z2 := zero;
  x3 := x1;
  z3 := one;
  swap := 0;
  for t := 254 downto 0 do
  begin
    kt := (DWORD(k[t shr 3]) shr (t and 7)) and 1;
    swap := swap xor kt;
    ZModBNCondSwap(x2, x3, swap);
    ZModBNCondSwap(z2, z3, swap);
    swap := kt;
    a := ZModBNAddMod(ctx.M, x2, z2);
    aa := ZModBNMontMul(ctx, a, a);
    b := ZModBNSubMod(ctx.M, x2, z2);
    bb := ZModBNMontMul(ctx, b, b);
    e := ZModBNSubMod(ctx.M, aa, bb);
    c := ZModBNAddMod(ctx.M, x3, z3);
    d := ZModBNSubMod(ctx.M, x3, z3);
    da := ZModBNMontMul(ctx, d, a);
    cb := ZModBNMontMul(ctx, c, b);
    t1 := ZModBNAddMod(ctx.M, da, cb);
    t2 := ZModBNSubMod(ctx.M, da, cb);
    x3 := ZModBNMontMul(ctx, t1, t1);
    z3 := ZModBNMontMul(ctx, x1, ZModBNMontMul(ctx, t2, t2));
    x2 := ZModBNMontMul(ctx, aa, bb);
    z2 := ZModBNMontMul(ctx, e, ZModBNAddMod(ctx.M, aa, ZModBNMontMul(ctx, a24, e)));
  end;
  ZModBNCondSwap(x2, x3, swap);
  ZModBNCondSwap(z2, z3, swap);
  zInv := ZModBNMontPow(ctx, z2, ZModBNFromHexBE(CZModEdPminus2Hex));
  res := ZModBNFromMont(ctx, ZModBNMontMul(ctx, x2, zInv));
  SetLength(Result, 32);
  ZModBNToBytesLE(res, @Result[0]);
end;

class function TModernCrypto.X25519_Base(const Scalar: TBytes): TBytes;
var
  u: TBytes;
begin
  Result := nil;
  if Length(Scalar) <> 32 then
    Exit;
  SetLength(u, 32);
  FillChar(u[0], 32, 0);
  u[0] := 9;
  Result := TModernCrypto.X25519(Scalar, u);
end;

{ ============================================================================ }
{ Section 2: Ed25519 (RFC 8032)                                                }
{ ============================================================================ }

type
  TZModEdPoint = record
    X, Y, Z, T: TZModBN256;
  end;

  TZModEdCtx = record
    fp: TZModMontCtx;
    fl: TZModMontCtx;
    one, zero: TZModBN256;
    d, d2, sqrtM1: TZModBN256;
    pMinus2, sqrtExp: TZModBN256;
    bx, by: TZModBN256;
  end;

procedure ZModEdInit(out E: TZModEdCtx);
begin
  ZModMontInit(E.fp, ZModBNFromHexBE(CZModP25519Hex));
  ZModMontInit(E.fl, ZModBNFromHexBE(CZModL25519Hex));
  E.one := ZModBNToMont(E.fp, ZModBNFromU64(1));
  E.zero := ZModBNZero;
  E.d := ZModBNToMont(E.fp, ZModBNFromHexBE(CZModEdDHex));
  E.d2 := ZModBNToMont(E.fp, ZModBNFromHexBE(CZModEdD2Hex));
  E.sqrtM1 := ZModBNToMont(E.fp, ZModBNFromHexBE(CZModEdSqrtM1Hex));
  E.pMinus2 := ZModBNFromHexBE(CZModEdPminus2Hex);
  E.sqrtExp := ZModBNFromHexBE(CZModEdSqrtExpHex);
  E.bx := ZModBNToMont(E.fp, ZModBNFromHexBE(CZModEdBxHex));
  E.by := ZModBNToMont(E.fp, ZModBNFromHexBE(CZModEdByHex));
end;

function ZModEdAdd(const E: TZModEdCtx; const P, Q: TZModEdPoint): TZModEdPoint;
var
  a, b, c, d, ee, f, g, h: TZModBN256;
begin
  a := ZModBNMontMul(E.fp, ZModBNSubMod(E.fp.M, P.Y, P.X), ZModBNSubMod(E.fp.M, Q.Y, Q.X));
  b := ZModBNMontMul(E.fp, ZModBNAddMod(E.fp.M, P.Y, P.X), ZModBNAddMod(E.fp.M, Q.Y, Q.X));
  c := ZModBNMontMul(E.fp, ZModBNMontMul(E.fp, P.T, Q.T), E.d2);
  d := ZModBNAddMod(E.fp.M, ZModBNMontMul(E.fp, P.Z, Q.Z), ZModBNMontMul(E.fp, P.Z, Q.Z));
  ee := ZModBNSubMod(E.fp.M, b, a);
  f := ZModBNSubMod(E.fp.M, d, c);
  g := ZModBNAddMod(E.fp.M, d, c);
  h := ZModBNAddMod(E.fp.M, b, a);
  Result.X := ZModBNMontMul(E.fp, ee, f);
  Result.Y := ZModBNMontMul(E.fp, g, h);
  Result.T := ZModBNMontMul(E.fp, ee, h);
  Result.Z := ZModBNMontMul(E.fp, f, g);
end;

function ZModEdDouble(const E: TZModEdCtx; const P: TZModEdPoint): TZModEdPoint;
var
  a, b, c, d, ee, f, g, h, xy: TZModBN256;
begin
  a := ZModBNMontMul(E.fp, P.X, P.X);
  b := ZModBNMontMul(E.fp, P.Y, P.Y);
  c := ZModBNMontMul(E.fp, P.Z, P.Z);
  c := ZModBNAddMod(E.fp.M, c, c);
  h := ZModBNAddMod(E.fp.M, a, b);
  xy := ZModBNAddMod(E.fp.M, P.X, P.Y);
  ee := ZModBNSubMod(E.fp.M, h, ZModBNMontMul(E.fp, xy, xy));
  g := ZModBNSubMod(E.fp.M, a, b);
  f := ZModBNAddMod(E.fp.M, c, g);
  Result.X := ZModBNMontMul(E.fp, ee, f);
  Result.Y := ZModBNMontMul(E.fp, g, h);
  Result.T := ZModBNMontMul(E.fp, ee, h);
  Result.Z := ZModBNMontMul(E.fp, f, g);
end;

function ZModEdScalarMul(const E: TZModEdCtx; const P: TZModEdPoint; const Scalar: TZModBN256): TZModEdPoint;
var
  i: Integer;
  R: TZModEdPoint;
begin
  R.X := E.zero;
  R.Y := E.one;
  R.Z := E.one;
  R.T := E.zero;
  for i := 255 downto 0 do
  begin
    R := ZModEdDouble(E, R);
    if ZModBNGetBit(Scalar, i) then
      R := ZModEdAdd(E, R, P);
  end;
  Result := R;
end;

function ZModEdBasePoint(const E: TZModEdCtx): TZModEdPoint;
begin
  Result.X := E.bx;
  Result.Y := E.by;
  Result.Z := E.one;
  Result.T := ZModBNMontMul(E.fp, E.bx, E.by);
end;

{
 * Encode a point into the 32-byte Ed25519 compressed form: little-endian y
 * with the least significant bit of x stored in the top bit.
 *}
function ZModEdEncode(const E: TZModEdCtx; const P: TZModEdPoint): TBytes;
var
  zInv, x, y: TZModBN256;
begin
  zInv := ZModBNMontPow(E.fp, P.Z, E.pMinus2);
  x := ZModBNFromMont(E.fp, ZModBNMontMul(E.fp, P.X, zInv));
  y := ZModBNFromMont(E.fp, ZModBNMontMul(E.fp, P.Y, zInv));
  SetLength(Result, 32);
  ZModBNToBytesLE(y, @Result[0]);
  if (x[0] and 1) <> 0 then
    Result[31] := Result[31] or $80;
end;

{
 * Decode a compressed Ed25519 point.  Returns False for non-canonical y,
 * x=0 with sign bit set, or when no square root exists (not on curve).
 *}
function ZModEdDecode(const E: TZModEdCtx; const Enc: TBytes; out P: TZModEdPoint): Boolean;
var
  buf: array [0 .. 31] of Byte;
  sign: Byte;
  yNorm, yMont, y2, u, v, w, xMont, x2, xNorm, vInv: TZModBN256;
begin
  Result := False;
  if Length(Enc) <> 32 then
    Exit;
  CopyPtr(@Enc[0], @buf[0], 32);
  sign := (buf[31] shr 7) and 1;
  buf[31] := buf[31] and $7F;
  yNorm := ZModBNFromBytesLE(@buf[0]);
  if ZModBNCmp(yNorm, E.fp.M) >= 0 then
    Exit;
  yMont := ZModBNToMont(E.fp, yNorm);
  y2 := ZModBNMontMul(E.fp, yMont, yMont);
  u := ZModBNSubMod(E.fp.M, y2, E.one);
  v := ZModBNAddMod(E.fp.M, ZModBNMontMul(E.fp, E.d, y2), E.one);
  vInv := ZModBNMontPow(E.fp, v, E.pMinus2);
  w := ZModBNMontMul(E.fp, u, vInv);
  xMont := ZModBNMontPow(E.fp, w, E.sqrtExp);
  x2 := ZModBNMontMul(E.fp, xMont, xMont);
  if ZModBNCmp(x2, w) <> 0 then
  begin
    xMont := ZModBNMontMul(E.fp, xMont, E.sqrtM1);
    x2 := ZModBNMontMul(E.fp, xMont, xMont);
    if ZModBNCmp(x2, w) <> 0 then
      Exit;
  end;
  xNorm := ZModBNFromMont(E.fp, xMont);
  if (xNorm[0] and 1) <> DWORD(sign) then
    xMont := ZModBNSubMod(E.fp.M, E.zero, xMont);
  if ZModBNIsZero(xNorm) and (sign <> 0) then
    Exit;
  P.X := xMont;
  P.Y := yMont;
  P.Z := E.one;
  P.T := ZModBNMontMul(E.fp, xMont, yMont);
  Result := True;
end;

class function TModernCrypto.Ed25519_PublicKey(const Seed: TBytes): TBytes;
var
  E: TZModEdCtx;
  ctx: TZModSha512Ctx;
  h: TSHA512Digest;
  sBytes: array [0 .. 31] of Byte;
  scalar: TZModBN256;
  B, A: TZModEdPoint;
begin
  Result := nil;
  if Length(Seed) <> 32 then
    Exit;
  ZModEdInit(E);
  ZModSha512Init(ctx);
  ZModSha512Update(ctx, @Seed[0], 32);
  ZModSha512Final(ctx, h);
  CopyPtr(@h[0], @sBytes[0], 32);
  sBytes[0] := sBytes[0] and 248;
  sBytes[31] := (sBytes[31] and 63) or 64;
  scalar := ZModBNFromBytesLE(@sBytes[0]);
  B := ZModEdBasePoint(E);
  A := ZModEdScalarMul(E, B, scalar);
  Result := ZModEdEncode(E, A);
end;

{
 * Sign with a caller supplied 32-byte nonce seed (hedged Ed25519).
 * The deterministic nonce r = SHA512(Nonce || prefix || Msg) is reduced
 * modulo L.  When Nonce is empty the standard RFC 8032 derivation
 * r = SHA512(prefix || Msg) is used.
 *}
function ZModEdSign(const Seed, Msg, Nonce: TBytes): TBytes;
var
  E: TZModEdCtx;
  ctx: TZModSha512Ctx;
  h, rDigest, kDigest: TSHA512Digest;
  sBytes: array [0 .. 31] of Byte;
  scalar, rScalar, kScalar, aMod: TZModBN256;
  sNorm, rMont, aMont, kMont, sMont: TZModBN256;
  B, R: TZModEdPoint;
  Renc, Aenc: TBytes;
begin
  Result := nil;
  if (Length(Seed) <> 32) then
    Exit;
  if (Length(Nonce) > 0) and (Length(Nonce) <> 32) then
    Exit;
  ZModEdInit(E);
  ZModSha512Init(ctx);
  ZModSha512Update(ctx, @Seed[0], 32);
  ZModSha512Final(ctx, h);
  CopyPtr(@h[0], @sBytes[0], 32);
  sBytes[0] := sBytes[0] and 248;
  sBytes[31] := (sBytes[31] and 63) or 64;
  scalar := ZModBNFromBytesLE(@sBytes[0]);
  B := ZModEdBasePoint(E);
  R := ZModEdScalarMul(E, B, scalar);
  Aenc := ZModEdEncode(E, R);

  { r = SHA512(prefix || msg) or SHA512(nonce || prefix || msg) }
  ZModSha512Init(ctx);
  if Length(Nonce) = 32 then
    ZModSha512Update(ctx, @Nonce[0], 32)
  else
  begin
    { prefix is h[32..63] }
  end;
  ZModSha512Update(ctx, @h[32], 32);
  if Length(Msg) > 0 then
    ZModSha512Update(ctx, @Msg[0], Length(Msg));
  ZModSha512Final(ctx, rDigest);
  rScalar := ZModBNReduceLE(E.fl, @rDigest[0], 64);
  R := ZModEdScalarMul(E, B, rScalar);
  Renc := ZModEdEncode(E, R);

  { k = SHA512(R || A || M) mod L }
  ZModSha512Init(ctx);
  ZModSha512Update(ctx, @Renc[0], 32);
  ZModSha512Update(ctx, @Aenc[0], 32);
  if Length(Msg) > 0 then
    ZModSha512Update(ctx, @Msg[0], Length(Msg));
  ZModSha512Final(ctx, kDigest);
  kScalar := ZModBNReduceLE(E.fl, @kDigest[0], 64);

  { S = (r + k * a) mod L }
  aMod := ZModBNReduceLE(E.fl, @sBytes[0], 32);
  rMont := ZModBNToMont(E.fl, rScalar);
  aMont := ZModBNToMont(E.fl, aMod);
  kMont := ZModBNToMont(E.fl, kScalar);
  sMont := ZModBNAddMod(E.fl.M, rMont, ZModBNMontMul(E.fl, kMont, aMont));
  sNorm := ZModBNFromMont(E.fl, sMont);
  SetLength(Result, 64);
  CopyPtr(@Renc[0], @Result[0], 32);
  ZModBNToBytesLE(sNorm, @Result[32]);
end;

class function TModernCrypto.Ed25519_Sign(const Seed, Msg: TBytes): TBytes;
var
  empty: TBytes;
begin
  empty := nil;
  Result := ZModEdSign(Seed, Msg, empty);
end;

class function TModernCrypto.Ed25519_Sign_WithNonce(const Seed, Msg, DeterministicNonce: TBytes): TBytes;
begin
  Result := ZModEdSign(Seed, Msg, DeterministicNonce);
end;

class function TModernCrypto.Ed25519_Verify(const Pub, Msg, Sig: TBytes): Boolean;
var
  E: TZModEdCtx;
  ctx: TZModSha512Ctx;
  kDigest: TSHA512Digest;
  A, R, sB, kA, rhs: TZModEdPoint;
  sRaw, kScalar: TZModBN256;
  lhsX, rhsX, lhsY, rhsY: TZModBN256;
  rEnc: TBytes;
begin
  Result := False;
  if (Length(Pub) <> 32) or (Length(Sig) <> 64) then
    Exit;
  ZModEdInit(E);
  if not ZModEdDecode(E, Pub, A) then
    Exit;
  rEnc := Copy(Sig, 0, 32);
  if not ZModEdDecode(E, rEnc, R) then
    Exit;
  sRaw := ZModBNFromBytesLE(@Sig[32]);
  if ZModBNCmp(sRaw, E.fl.M) >= 0 then
    Exit;
  { k = SHA512(R || A || M) mod L }
  ZModSha512Init(ctx);
  ZModSha512Update(ctx, @rEnc[0], 32);
  ZModSha512Update(ctx, @Pub[0], 32);
  if Length(Msg) > 0 then
    ZModSha512Update(ctx, @Msg[0], Length(Msg));
  ZModSha512Final(ctx, kDigest);
  kScalar := ZModBNReduceLE(E.fl, @kDigest[0], 64);
  { Check [S]B == R + [k]A using projective cross-multiplication }
  sB := ZModEdScalarMul(E, ZModEdBasePoint(E), sRaw);
  kA := ZModEdScalarMul(E, A, kScalar);
  rhs := ZModEdAdd(E, R, kA);
  lhsX := ZModBNMontMul(E.fp, sB.X, rhs.Z);
  rhsX := ZModBNMontMul(E.fp, rhs.X, sB.Z);
  lhsY := ZModBNMontMul(E.fp, sB.Y, rhs.Z);
  rhsY := ZModBNMontMul(E.fp, rhs.Y, sB.Z);
  Result := (ZModBNCmp(lhsX, rhsX) = 0) and (ZModBNCmp(lhsY, rhsY) = 0);
end;