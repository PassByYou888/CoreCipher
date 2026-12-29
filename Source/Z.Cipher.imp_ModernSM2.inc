{
 * ============================================================================
 * Z.Cipher.imp_ModernSM2.inc
 *
 * SM2 public-key algorithms over the recommended 256-bit prime curve
 * (GM/T 0003-2012 / GB/T 32918):
 *   - key derivation (d -> [d]G)
 *   - digital signature with user ID (ZA = SM3(ENTL || ID || a || b || xG ||
 *     yG || xA || yA), e = SM3(ZA || M))
 *   - public key encryption (C1 || C2 || C3 with the SM3-based KDF)
 *   - SM3 digest for ZA / e / C3
 *
 * Curve: y^2 = x^3 + a*x + b (mod p), a = p - 3.
 * Field and scalar arithmetic use TZModMontCtx from ModernBigNum.inc.
 * ============================================================================
 *}

const
  CZModSm2PHex = 'FFFFFFFEFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF00000000FFFFFFFFFFFFFFFF';
  CZModSm2BHex = '28E9FA9E9D9F5E344D5A9E4BCF6509A7F39789F515AB8F92DDBCBD414D940E93';
  CZModSm2NHex = 'FFFFFFFEFFFFFFFFFFFFFFFFFFFFFFFF7203DF6B21C6052B53BBF40939D54123';
  CZModSm2NMinus2Hex = 'FFFFFFFEFFFFFFFFFFFFFFFFFFFFFFFF7203DF6B21C6052B53BBF40939D54121';
  CZModSm2GxHex = '32C4AE2C1F1981195F9904466A39C9948FE30BBFF2660BE1715A4589334C74C7';
  CZModSm2GyHex = 'BC3736A2F4F6779C59BDCEE36B692153D0A9877CC62A474002DF32E52139F0A0';

type
  TZModSm2Ctx = record
    fp: TZModMontCtx;
    fn: TZModMontCtx;
    a: TZModBN256;   { -3 mod p, Montgomery form }
    b: TZModBN256;   { curve b, Montgomery form }
    gx, gy: TZModBN256; { generator, Montgomery form }
    one: TZModBN256; { field one, Montgomery form }
    gxNorm, gyNorm: TZModBN256;
  end;

  TZModSm2Point = record
    X, Y, Z: TZModBN256; { Jacobian coordinates, Montgomery form }
  end;

procedure ZModSm2Init(out C: TZModSm2Ctx);
begin
  ZModMontInit(C.fp, ZModBNFromHexBE(CZModSm2PHex));
  ZModMontInit(C.fn, ZModBNFromHexBE(CZModSm2NHex));
  C.one := ZModBNToMont(C.fp, ZModBNFromU64(1));
  C.a := ZModBNSubMod(C.fp.M, ZModBNZero, ZModBNToMont(C.fp, ZModBNFromU64(3)));
  C.b := ZModBNToMont(C.fp, ZModBNFromHexBE(CZModSm2BHex));
  C.gxNorm := ZModBNFromHexBE(CZModSm2GxHex);
  C.gyNorm := ZModBNFromHexBE(CZModSm2GyHex);
  C.gx := ZModBNToMont(C.fp, C.gxNorm);
  C.gy := ZModBNToMont(C.fp, C.gyNorm);
end;

function ZModSm2Infinity: TZModSm2Point;
begin
  Result.X := ZModBNZero;
  Result.Y := ZModBNZero;
  Result.Z := ZModBNZero;
end;

function ZModSm2IsInfinity(const P: TZModSm2Point): Boolean;
begin
  Result := ZModBNIsZero(P.Z);
end;

function ZModSm2PointFromAffine(const C: TZModSm2Ctx; const ax, ay: TZModBN256): TZModSm2Point;
begin
  Result.X := ax;
  Result.Y := ay;
  Result.Z := C.one;
end;

function ZModSm2Double(const C: TZModSm2Ctx; const P: TZModSm2Point): TZModSm2Point;
var
  yy, s, m, zz, zzzz, x2, t: TZModBN256;
begin
  if ZModSm2IsInfinity(P) or ZModBNIsZero(P.Y) then
  begin
    Result := ZModSm2Infinity;
    Exit;
  end;
  yy := ZModBNMontMul(C.fp, P.Y, P.Y);
  s := ZModBNMontMul(C.fp, P.X, yy);
  s := ZModBNAddMod(C.fp.M, s, s);
  s := ZModBNAddMod(C.fp.M, s, s);
  x2 := ZModBNMontMul(C.fp, P.X, P.X);
  t := ZModBNAddMod(C.fp.M, x2, x2);
  x2 := ZModBNAddMod(C.fp.M, t, x2); { 3*X^2 }
  zz := ZModBNMontMul(C.fp, P.Z, P.Z);
  zzzz := ZModBNMontMul(C.fp, zz, zz);
  m := ZModBNAddMod(C.fp.M, x2, ZModBNMontMul(C.fp, C.a, zzzz));
  Result.X := ZModBNSubMod(C.fp.M, ZModBNMontMul(C.fp, m, m), ZModBNAddMod(C.fp.M, s, s));
  t := ZModBNSubMod(C.fp.M, s, Result.X);
  t := ZModBNMontMul(C.fp, m, t);
  x2 := ZModBNMontMul(C.fp, yy, yy);
  x2 := ZModBNAddMod(C.fp.M, x2, x2);
  x2 := ZModBNAddMod(C.fp.M, x2, x2);
  x2 := ZModBNAddMod(C.fp.M, x2, x2); { 8*Y^4 }
  Result.Y := ZModBNSubMod(C.fp.M, t, x2);
  Result.Z := ZModBNMontMul(C.fp, P.Y, P.Z);
  Result.Z := ZModBNAddMod(C.fp.M, Result.Z, Result.Z);
end;

{
 * Mixed Jacobian + affine addition.
 *}
function ZModSm2AddMixed(const C: TZModSm2Ctx; const P: TZModSm2Point; const qx, qy: TZModBN256): TZModSm2Point;
var
  zz, u2, s2, h, r, hh, hhh, v, t: TZModBN256;
begin
  if ZModSm2IsInfinity(P) then
  begin
    Result := ZModSm2PointFromAffine(C, qx, qy);
    Exit;
  end;
  zz := ZModBNMontMul(C.fp, P.Z, P.Z);
  u2 := ZModBNMontMul(C.fp, qx, zz);
  s2 := ZModBNMontMul(C.fp, qy, ZModBNMontMul(C.fp, P.Z, zz));
  h := ZModBNSubMod(C.fp.M, u2, P.X);
  r := ZModBNSubMod(C.fp.M, s2, P.Y);
  if ZModBNIsZero(h) then
  begin
    if ZModBNIsZero(r) then
      Result := ZModSm2Double(C, P)
    else
      Result := ZModSm2Infinity;
    Exit;
  end;
  hh := ZModBNMontMul(C.fp, h, h);
  hhh := ZModBNMontMul(C.fp, h, hh);
  v := ZModBNMontMul(C.fp, P.X, hh);
  Result.X := ZModBNSubMod(C.fp.M, ZModBNMontMul(C.fp, r, r), hhh);
  Result.X := ZModBNSubMod(C.fp.M, Result.X, ZModBNAddMod(C.fp.M, v, v));
  t := ZModBNMontMul(C.fp, r, ZModBNSubMod(C.fp.M, v, Result.X));
  Result.Y := ZModBNSubMod(C.fp.M, t, ZModBNMontMul(C.fp, P.Y, hhh));
  Result.Z := ZModBNMontMul(C.fp, P.Z, h);
end;

{
 * Full Jacobian + Jacobian addition (used to add [s]G and [t]P).
 *}
function ZModSm2Add(const C: TZModSm2Ctx; const P, Q: TZModSm2Point): TZModSm2Point;
var
  z1z1, z2z2, u1, u2, s1, s2, h, r, hh, hhh, v, t: TZModBN256;
begin
  if ZModSm2IsInfinity(P) then
  begin
    Result := Q;
    Exit;
  end;
  if ZModSm2IsInfinity(Q) then
  begin
    Result := P;
    Exit;
  end;
  z1z1 := ZModBNMontMul(C.fp, P.Z, P.Z);
  z2z2 := ZModBNMontMul(C.fp, Q.Z, Q.Z);
  u1 := ZModBNMontMul(C.fp, P.X, z2z2);
  u2 := ZModBNMontMul(C.fp, Q.X, z1z1);
  s1 := ZModBNMontMul(C.fp, P.Y, ZModBNMontMul(C.fp, Q.Z, z2z2));
  s2 := ZModBNMontMul(C.fp, Q.Y, ZModBNMontMul(C.fp, P.Z, z1z1));
  h := ZModBNSubMod(C.fp.M, u2, u1);
  r := ZModBNSubMod(C.fp.M, s2, s1);
  if ZModBNIsZero(h) then
  begin
    if ZModBNIsZero(r) then
      Result := ZModSm2Double(C, P)
    else
      Result := ZModSm2Infinity;
    Exit;
  end;
  hh := ZModBNMontMul(C.fp, h, h);
  hhh := ZModBNMontMul(C.fp, h, hh);
  v := ZModBNMontMul(C.fp, u1, hh);
  Result.X := ZModBNSubMod(C.fp.M, ZModBNMontMul(C.fp, r, r), hhh);
  Result.X := ZModBNSubMod(C.fp.M, Result.X, ZModBNAddMod(C.fp.M, v, v));
  t := ZModBNMontMul(C.fp, r, ZModBNSubMod(C.fp.M, v, Result.X));
  Result.Y := ZModBNSubMod(C.fp.M, t, ZModBNMontMul(C.fp, s1, hhh));
  Result.Z := ZModBNMontMul(C.fp, ZModBNMontMul(C.fp, P.Z, Q.Z), h);
end;

{
 * Scalar multiplication [k]P where P is affine (Montgomery form).
 *}
function ZModSm2ScalarMul(const C: TZModSm2Ctx; const K: TZModBN256; const px, py: TZModBN256): TZModSm2Point;
var
  i: Integer;
begin
  Result := ZModSm2Infinity;
  for i := 255 downto 0 do
  begin
    Result := ZModSm2Double(C, Result);
    if ZModBNGetBit(K, i) then
      Result := ZModSm2AddMixed(C, Result, px, py);
  end;
end;

{
 * Convert a Jacobian point to affine normal-form coordinates.
 *}
function ZModSm2ToAffineNormal(const C: TZModSm2Ctx; const P: TZModSm2Point; out x, y: TZModBN256): Boolean;
var
  zInv, zInv2, zInv3, xM, yM, pMinus2: TZModBN256;
begin
  Result := False;
  x := ZModBNZero;
  y := ZModBNZero;
  if ZModSm2IsInfinity(P) then
    Exit;
  pMinus2 := ZModBNFromHexBE('FFFFFFFEFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF00000000FFFFFFFFFFFFFFFD');
  zInv := ZModBNMontPow(C.fp, P.Z, pMinus2);
  zInv2 := ZModBNMontMul(C.fp, zInv, zInv);
  zInv3 := ZModBNMontMul(C.fp, zInv2, zInv);
  xM := ZModBNMontMul(C.fp, P.X, zInv2);
  yM := ZModBNMontMul(C.fp, P.Y, zInv3);
  x := ZModBNFromMont(C.fp, xM);
  y := ZModBNFromMont(C.fp, yM);
  Result := True;
end;

{
 * Append helpers for building SM3 inputs.
 *}
procedure ZModBytesAppend(var Dst: TBytes; const Src: TBytes);
var
  oldLen: Integer;
begin
  oldLen := Length(Dst);
  SetLength(Dst, oldLen + Length(Src));
  if Length(Src) > 0 then
    Move(Src[0], Dst[oldLen], Length(Src));
end;

procedure ZModBytesAppendPtr(var Dst: TBytes; p: PByte; Len: Integer);
var
  oldLen: Integer;
begin
  oldLen := Length(Dst);
  SetLength(Dst, oldLen + Len);
  if Len > 0 then
    Move(p^, Dst[oldLen], Len);
end;

function ZModBNToBytesBE32(const A: TZModBN256): TBytes;
begin
  SetLength(Result, 32);
  ZModBNToBytesBE(A, @Result[0]);
end;

function ZModBNFromBytesBE32(p: PByte): TZModBN256;
begin
  Result := ZModBNFromBytesBE(p);
end;

{
 * Build ZA = SM3(ENTL || ID || a || b || xG || yG || xA || yA).
 *}
function ZModSm2ComputeZA(const C: TZModSm2Ctx; const ID: TBytes; const xA, yA: TZModBN256): TBytes;
var
  buf: TBytes;
  entl: array [0 .. 1] of Byte;
  bits: Integer;
  aNorm, bNorm: TZModBN256;
begin
  bits := Length(ID) * 8;
  entl[0] := Byte((bits shr 8) and $FF);
  entl[1] := Byte(bits and $FF);
  buf := nil;
  ZModBytesAppendPtr(buf, @entl[0], 2);
  ZModBytesAppend(buf, ID);
  aNorm := ZModBNFromHexBE('FFFFFFFEFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF00000000FFFFFFFFFFFFFFFC');
  bNorm := ZModBNFromHexBE(CZModSm2BHex);
  ZModBytesAppend(buf, ZModBNToBytesBE32(aNorm));
  ZModBytesAppend(buf, ZModBNToBytesBE32(bNorm));
  ZModBytesAppend(buf, ZModBNToBytesBE32(C.gxNorm));
  ZModBytesAppend(buf, ZModBNToBytesBE32(C.gyNorm));
  ZModBytesAppend(buf, ZModBNToBytesBE32(xA));
  ZModBytesAppend(buf, ZModBNToBytesBE32(yA));
  Result := TModernCrypto.SM3(buf);
end;

{
 * Reduce a 32-byte big-endian digest modulo the group order n.
 *}
function ZModSm2ReduceModN(const C: TZModSm2Ctx; const Digest: TBytes): TZModBN256;
begin
  Result := ZModBNFromBytesBE(@Digest[0]);
  while ZModBNCmp(Result, C.fn.M) >= 0 do
    Result := ZModBNSubMod(C.fn.M, Result, C.fn.M);
end;

{
 * Check that an affine coordinate pair lies on the SM2 curve.
 *}
function ZModSm2IsOnCurve(const C: TZModSm2Ctx; const xNorm, yNorm: TZModBN256): Boolean;
var
  x, y, lhs, rhs, x2, x3, ax: TZModBN256;
begin
  Result := False;
  if (ZModBNCmp(xNorm, C.fp.M) >= 0) or (ZModBNCmp(yNorm, C.fp.M) >= 0) then
    Exit;
  if ZModBNIsZero(xNorm) or ZModBNIsZero(yNorm) then
    Exit;
  x := ZModBNToMont(C.fp, xNorm);
  y := ZModBNToMont(C.fp, yNorm);
  lhs := ZModBNMontMul(C.fp, y, y);
  x2 := ZModBNMontMul(C.fp, x, x);
  x3 := ZModBNMontMul(C.fp, x2, x);
  ax := ZModBNMontMul(C.fp, C.a, x);
  rhs := ZModBNAddMod(C.fp.M, ZModBNAddMod(C.fp.M, x3, ax), C.b);
  Result := ZModBNCmp(lhs, rhs) = 0;
end;

function ZModSm2DecodePoint(const C: TZModSm2Ctx; const Enc: TBytes; out xNorm, yNorm: TZModBN256): Boolean;
begin
  Result := False;
  if Length(Enc) <> 64 then
    Exit;
  xNorm := ZModBNFromBytesBE(@Enc[0]);
  yNorm := ZModBNFromBytesBE(@Enc[32]);
  Result := ZModSm2IsOnCurve(C, xNorm, yNorm);
end;

class function TModernCrypto.SM2_PublicKeyFromPrivate(const Priv: TBytes): TBytes;
var
  C: TZModSm2Ctx;
  d, x, y: TZModBN256;
  P: TZModSm2Point;
begin
  Result := nil;
  if Length(Priv) <> 32 then
    Exit;
  ZModSm2Init(C);
  d := ZModBNFromBytesBE(@Priv[0]);
  if ZModBNIsZero(d) or (ZModBNCmp(d, C.fn.M) >= 0) then
    Exit;
  P := ZModSm2ScalarMul(C, d, C.gx, C.gy);
  if not ZModSm2ToAffineNormal(C, P, x, y) then
    Exit;
  SetLength(Result, 64);
  ZModBNToBytesBE(x, @Result[0]);
  ZModBNToBytesBE(y, @Result[32]);
end;

{
 * Reduce a field-sized normal value modulo n (n is close to 2^256, so at
 * most one subtraction is normally needed; loop keeps it general).
 *}
function ZModSm2ModN(const C: TZModSm2Ctx; const A: TZModBN256): TZModBN256;
begin
  Result := A;
  while ZModBNCmp(Result, C.fn.M) >= 0 do
    Result := ZModBNSubMod(C.fn.M, Result, C.fn.M);
end;

{
 * SM2 KDF (GM/T 0003 4.2.3): Ha = SM3(Z || ct_be32), ct = 1,2,...
 * Returns OutLen bytes, or all-zero when OutLen is zero.
 *}
function ZModSm2KDF(const Z: TBytes; OutLen: Integer): TBytes;
var
  ct: DWORD;
  pos, take: Integer;
  buf, block: TBytes;
  ctBytes: array [0 .. 3] of Byte;
begin
  SetLength(Result, OutLen);
  pos := 0;
  ct := 1;
  while pos < OutLen do
  begin
    buf := nil;
    ZModBytesAppend(buf, Z);
    ZModStoreBE32(@ctBytes[0], ct);
    ZModBytesAppendPtr(buf, @ctBytes[0], 4);
    block := TModernCrypto.SM3(buf);
    take := OutLen - pos;
    if take > 32 then
      take := 32;
    Move(block[0], Result[pos], take);
    Inc(pos, take);
    Inc(ct);
  end;
end;

function ZModSm2SignInternal(Priv, ID, Msg, K: TBytes): TBytes;
var
  C: TZModSm2Ctx;
  d, kVal, xA, yA, x1, y1, e, x1N, r, rd, s, onePlusD, nMinus2, kM, dM, inv: TZModBN256;
  pub, za, data, digest: TBytes;
  Ppub, P1: TZModSm2Point;
begin
  Result := nil;
  if (Length(Priv) <> 32) or (Length(K) <> 32) then
    Exit;
  ZModSm2Init(C);
  d := ZModBNFromBytesBE(@Priv[0]);
  kVal := ZModBNFromBytesBE(@K[0]);
  if ZModBNIsZero(d) or (ZModBNCmp(d, C.fn.M) >= 0) then
    Exit;
  if ZModBNIsZero(kVal) or (ZModBNCmp(kVal, C.fn.M) >= 0) then
    Exit;
  Ppub := ZModSm2ScalarMul(C, d, C.gx, C.gy);
  if not ZModSm2ToAffineNormal(C, Ppub, xA, yA) then
    Exit;
  pub := nil;
  ZModBytesAppend(pub, ZModBNToBytesBE32(xA));
  ZModBytesAppend(pub, ZModBNToBytesBE32(yA));
  za := ZModSm2ComputeZA(C, ID, xA, yA);
  data := nil;
  ZModBytesAppend(data, za);
  ZModBytesAppend(data, Msg);
  digest := TModernCrypto.SM3(data);
  e := ZModSm2ReduceModN(C, digest);

  P1 := ZModSm2ScalarMul(C, kVal, C.gx, C.gy);
  if not ZModSm2ToAffineNormal(C, P1, x1, y1) then
    Exit;
  x1N := ZModSm2ModN(C, x1);
  r := ZModBNAddMod(C.fn.M, e, x1N);
  if ZModBNIsZero(r) then
    Exit;
  if ZModBNIsZero(ZModBNAddMod(C.fn.M, r, kVal)) then
    Exit;

  onePlusD := ZModBNAddMod(C.fn.M, ZModBNToMont(C.fn, ZModBNFromU64(1)), ZModBNToMont(C.fn, d));
  nMinus2 := ZModBNFromHexBE(CZModSm2NMinus2Hex);
  inv := ZModBNMontPow(C.fn, onePlusD, nMinus2);
  kM := ZModBNToMont(C.fn, kVal);
  dM := ZModBNToMont(C.fn, d);
  rd := ZModBNMontMul(C.fn, ZModBNToMont(C.fn, r), dM);
  s := ZModBNMontMul(C.fn, inv, ZModBNSubMod(C.fn.M, kM, rd));
  s := ZModBNFromMont(C.fn, s);
  if ZModBNIsZero(s) then
    Exit;
  SetLength(Result, 64);
  ZModBNToBytesBE(r, @Result[0]);
  ZModBNToBytesBE(s, @Result[32]);
end;

class function TModernCrypto.SM2_Sign_WithK(const Priv, ID, Msg, K: TBytes): TBytes;
begin
  Result := ZModSm2SignInternal(Priv, ID, Msg, K);
end;

class function TModernCrypto.SM2_Sign(const Priv, ID, Msg: TBytes): TBytes;
var
  K: TBytes;
  attempt: Integer;
begin
  Result := nil;
  for attempt := 1 to 100 do
  begin
    K := TModernCrypto.SecureRandom(32);
    Result := ZModSm2SignInternal(Priv, ID, Msg, K);
    if Result <> nil then
      Exit;
  end;
end;

class function TModernCrypto.SM2_Verify(const Pub, ID, Msg, Sig: TBytes): Boolean;
var
  C: TZModSm2Ctx;
  xA, yA, r, s, t, x1, e, tR, x1N, Rc: TZModBN256;
  za, data, digest: TBytes;
  P1, P2, P: TZModSm2Point;
begin
  Result := False;
  if (Length(Pub) <> 64) or (Length(Sig) <> 64) then
    Exit;
  ZModSm2Init(C);
  if not ZModSm2DecodePoint(C, Pub, xA, yA) then
    Exit;
  r := ZModBNFromBytesBE(@Sig[0]);
  s := ZModBNFromBytesBE(@Sig[32]);
  if ZModBNIsZero(r) or (ZModBNCmp(r, C.fn.M) >= 0) then
    Exit;
  if ZModBNIsZero(s) or (ZModBNCmp(s, C.fn.M) >= 0) then
    Exit;
  za := ZModSm2ComputeZA(C, ID, xA, yA);
  data := nil;
  ZModBytesAppend(data, za);
  ZModBytesAppend(data, Msg);
  digest := TModernCrypto.SM3(data);
  e := ZModSm2ReduceModN(C, digest);
  t := ZModBNAddMod(C.fn.M, r, s);
  if ZModBNIsZero(t) then
    Exit;
  P1 := ZModSm2ScalarMul(C, s, C.gx, C.gy);
  P2 := ZModSm2ScalarMul(C, t, ZModBNToMont(C.fp, xA), ZModBNToMont(C.fp, yA));
  P := ZModSm2Add(C, P1, P2);
  if ZModSm2IsInfinity(P) then
    Exit;
  if not ZModSm2ToAffineNormal(C, P, x1, tR) then
    Exit;
  x1N := ZModSm2ModN(C, x1);
  Rc := ZModBNAddMod(C.fn.M, e, x1N);
  Result := ZModBNCmp(Rc, r) = 0;
end;

function ZModSm2EncryptInternal(Pub, Msg, K: TBytes): TBytes;
var
  C: TZModSm2Ctx;
  xB, yB, kVal, x1, y1, x2, y2: TZModBN256;
  P1, PS: TZModSm2Point;
  c1, x2b, y2b, zb, t, c2, c3buf, c3: TBytes;
  i: Integer;
  allZero: Boolean;
begin
  Result := nil;
  if Length(Pub) <> 64 then
    Exit;
  if Length(K) <> 32 then
    Exit;
  ZModSm2Init(C);
  if not ZModSm2DecodePoint(C, Pub, xB, yB) then
    Exit;
  kVal := ZModBNFromBytesBE(@K[0]);
  if ZModBNIsZero(kVal) or (ZModBNCmp(kVal, C.fn.M) >= 0) then
    Exit;
  P1 := ZModSm2ScalarMul(C, kVal, C.gx, C.gy);
  if not ZModSm2ToAffineNormal(C, P1, x1, y1) then
    Exit;
  PS := ZModSm2ScalarMul(C, kVal, ZModBNToMont(C.fp, xB), ZModBNToMont(C.fp, yB));
  if not ZModSm2ToAffineNormal(C, PS, x2, y2) then
    Exit;
  c1 := nil;
  ZModBytesAppend(c1, ZModBNToBytesBE32(x1));
  ZModBytesAppend(c1, ZModBNToBytesBE32(y1));
  x2b := ZModBNToBytesBE32(x2);
  y2b := ZModBNToBytesBE32(y2);
  zb := nil;
  ZModBytesAppend(zb, x2b);
  ZModBytesAppend(zb, y2b);
  t := ZModSm2KDF(zb, Length(Msg));
  allZero := True;
  for i := 0 to High(t) do
    if t[i] <> 0 then
    begin
      allZero := False;
      Break;
    end;
  if (Length(Msg) > 0) and allZero then
    Exit;
  c2 := nil;
  SetLength(c2, Length(Msg));
  for i := 0 to High(Msg) do
    c2[i] := Msg[i] xor t[i];
  c3buf := nil;
  ZModBytesAppend(c3buf, x2b);
  ZModBytesAppend(c3buf, Msg);
  ZModBytesAppend(c3buf, y2b);
  c3 := TModernCrypto.SM3(c3buf);
  Result := nil;
  ZModBytesAppend(Result, c1);
  ZModBytesAppend(Result, c2);
  ZModBytesAppend(Result, c3);
end;

class function TModernCrypto.SM2_Encrypt_WithK(const Pub, Msg, K: TBytes): TBytes;
begin
  Result := ZModSm2EncryptInternal(Pub, Msg, K);
end;

class function TModernCrypto.SM2_Encrypt(const Pub, Msg: TBytes): TBytes;
var
  K: TBytes;
  attempt: Integer;
begin
  Result := nil;
  for attempt := 1 to 100 do
  begin
    K := TModernCrypto.SecureRandom(32);
    Result := ZModSm2EncryptInternal(Pub, Msg, K);
    if Result <> nil then
      Exit;
  end;
end;

class function TModernCrypto.SM2_Decrypt(const Priv, Cipher: TBytes; out Plain: TBytes): Boolean;
var
  C: TZModSm2Ctx;
  d, x1, y1, x2, y2: TZModBN256;
  P: TZModSm2Point;
  c1, c2, c3, x2b, y2b, zb, t, msg, c3buf: TBytes;
  cLen, msgLen, i: Integer;
begin
  Result := False;
  Plain := nil;
  if Length(Priv) <> 32 then
    Exit;
  cLen := Length(Cipher);
  if cLen < 96 then
    Exit;
  ZModSm2Init(C);
  d := ZModBNFromBytesBE(@Priv[0]);
  if ZModBNIsZero(d) or (ZModBNCmp(d, C.fn.M) >= 0) then
    Exit;
  c1 := Copy(Cipher, 0, 64);
  if not ZModSm2DecodePoint(C, c1, x1, y1) then
    Exit;
  msgLen := cLen - 96;
  c2 := Copy(Cipher, 64, msgLen);
  c3 := Copy(Cipher, 64 + msgLen, 32);
  P := ZModSm2ScalarMul(C, d, ZModBNToMont(C.fp, x1), ZModBNToMont(C.fp, y1));
  if not ZModSm2ToAffineNormal(C, P, x2, y2) then
    Exit;
  x2b := ZModBNToBytesBE32(x2);
  y2b := ZModBNToBytesBE32(y2);
  zb := nil;
  ZModBytesAppend(zb, x2b);
  ZModBytesAppend(zb, y2b);
  t := ZModSm2KDF(zb, msgLen);
  SetLength(msg, msgLen);
  for i := 0 to msgLen - 1 do
    msg[i] := c2[i] xor t[i];
  c3buf := nil;
  ZModBytesAppend(c3buf, x2b);
  ZModBytesAppend(c3buf, msg);
  ZModBytesAppend(c3buf, y2b);
  c3buf := TModernCrypto.SM3(c3buf);
  if not ZModConstTimeEq(@c3buf[0], @c3[0], 32) then
    Exit;
  Plain := msg;
  Result := True;
end;