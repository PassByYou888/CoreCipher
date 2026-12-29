{
 * ============================================================================
 * Z.Cipher.imp_ModernMLDSA.inc
 *
 * ML-DSA (FIPS 204) over R_q = Z_q[X]/(X^256 + 1), q = 8380417.
 * Implements ML-DSA-44, ML-DSA-65 and ML-DSA-87:
 *   - KeyGen_internal(xi)           (Algorithm 6)
 *   - Sign_internal(sk, M', rnd)    (Algorithm 7)
 *   - Verify_internal(pk, M', sig)  (Algorithm 8)
 *
 * The public entry points use the pure ML-DSA interface with an empty context
 * string, i.e. M' = 0x00 || 0x00 || M (FIPS 204 Algorithms 2/3).  Sign_Internal
 * accepts a caller-supplied 32-byte hedging value rnd; 32 zero bytes select
 * the deterministic variant.
 * ============================================================================
 *}

type
  TZModDsaPoly = array [0 .. 255] of Integer;
  TZModDsaVec = array [0 .. 7] of TZModDsaPoly;
  TZModDsaMat = array [0 .. 7, 0 .. 7] of TZModDsaPoly;
  TZModDsaBytes32 = array [0 .. 31] of Byte;
  TZModDsaPrf64 = array [0 .. 63] of Byte;

  TZModDsaParams = record
    k, l, eta, tau, omega, gamma1, gamma2, beta, d, cTildeLen: Integer;
    pkLen, skLen, sigLen: Integer;
    sBits, sBytes: Integer;
    zBits, zBytes: Integer;
    wBits, wBytes: Integer;
  end;

const
  CZModDsaQ = 8380417;
  CZModDsaInv256 = 8347681; { 256^-1 mod q }

{
 * Reduce a signed integer into [0, q).
 *}
function ZModDsaModQ(x: Int64): Integer; inline;
begin
  x := x mod CZModDsaQ;
  if x < 0 then
    Inc(x, CZModDsaQ);
  Result := Integer(x);
end;

function ZModDsaPowMod(base, exp, m: Integer): Integer;
var
  r: Int64;
begin
  r := 1;
  base := base mod m;
  while exp > 0 do
  begin
    if (exp and 1) <> 0 then
      r := (r * base) mod m;
    base := (Int64(base) * base) mod m;
    exp := exp shr 1;
  end;
  Result := Integer(r);
end;

function ZModDsaBitRev8(x: Integer): Integer;
var
  i: Integer;
begin
  Result := 0;
  for i := 0 to 7 do
  begin
    Result := (Result shl 1) or (x and 1);
    x := x shr 1;
  end;
end;

{
 * zeta_k = 1753^BitRev8(k) mod q, the roots-of-unity table for Dilithium.
 *}
function ZModDsaZeta(k: Integer): Integer; inline;
begin
  Result := ZModDsaPowMod(1753, ZModDsaBitRev8(k), CZModDsaQ);
end;

{
 * Forward NTT (Cooley-Tukey).  Inputs may be signed; every coefficient is
 * reduced modulo q before the butterflies.
 *}
procedure ZModDsaNTT(var f: TZModDsaPoly);
var
  i, k, len, start, j, zeta: Integer;
  t: Int64;
  u, v: Integer;
begin
  for i := 0 to 255 do
    f[i] := ZModDsaModQ(f[i]);
  k := 0;
  len := 128;
  while len > 0 do
  begin
    start := 0;
    while start < 256 do
    begin
      Inc(k);
      zeta := ZModDsaZeta(k);
      for j := start to start + len - 1 do
      begin
        t := Int64(zeta) * Int64(f[j + len]) mod CZModDsaQ;
        u := f[j] + Integer(t);
        if u >= CZModDsaQ then
          Dec(u, CZModDsaQ);
        v := f[j] - Integer(t);
        if v < 0 then
          Inc(v, CZModDsaQ);
        f[j] := u;
        f[j + len] := v;
      end;
      Inc(start, len * 2);
    end;
    len := len shr 1;
  end;
end;

{
 * Inverse NTT (Gentleman-Sande) followed by multiplication by 256^-1.
 *}
procedure ZModDsaInvNTT(var f: TZModDsaPoly);
var
  i, k, len, start, j, zeta: Integer;
  u, v: Integer;
begin
  for i := 0 to 255 do
    f[i] := ZModDsaModQ(f[i]);
  k := 256;
  len := 1;
  while len < 256 do
  begin
    start := 0;
    while start < 256 do
    begin
      Dec(k);
      zeta := CZModDsaQ - ZModDsaZeta(k);
      if zeta = CZModDsaQ then
        zeta := 0;
      for j := start to start + len - 1 do
      begin
        u := f[j] + f[j + len];
        if u >= CZModDsaQ then
          Dec(u, CZModDsaQ);
        v := f[j] - f[j + len];
        if v < 0 then
          Inc(v, CZModDsaQ);
        f[j] := u;
        f[j + len] := Integer(Int64(zeta) * Int64(v) mod CZModDsaQ);
      end;
      Inc(start, len * 2);
    end;
    len := len shl 1;
  end;
  for i := 0 to 255 do
    f[i] := Integer(Int64(f[i]) * CZModDsaInv256 mod CZModDsaQ);
end;

procedure ZModDsaPolyZero(var f: TZModDsaPoly);
var
  i: Integer;
begin
  for i := 0 to 255 do
    f[i] := 0;
end;

{
 * a := (a + b) mod q.
 *}
procedure ZModDsaPolyAddMod(var a: TZModDsaPoly; const b: TZModDsaPoly);
var
  i: Integer;
begin
  for i := 0 to 255 do
    a[i] := ZModDsaModQ(Int64(a[i]) + Int64(b[i]));
end;

{
 * a := (a - b) mod q.
 *}
procedure ZModDsaPolySubMod(var a: TZModDsaPoly; const b: TZModDsaPoly);
var
  i: Integer;
begin
  for i := 0 to 255 do
    a[i] := ZModDsaModQ(Int64(a[i]) - Int64(b[i]));
end;

{
 * res := a * b coefficient-wise in the NTT domain.
 *}
procedure ZModDsaPolyMulNTT(var res: TZModDsaPoly; const a, b: TZModDsaPoly);
var
  i: Integer;
begin
  for i := 0 to 255 do
    res[i] := Integer(Int64(a[i]) * Int64(b[i]) mod CZModDsaQ);
end;

{
 * a := a * scalar mod q.
 *}
procedure ZModDsaPolyScale(var a: TZModDsaPoly; scalar: Integer);
var
  i: Integer;
begin
  for i := 0 to 255 do
    a[i] := Integer(Int64(a[i]) * Int64(scalar) mod CZModDsaQ);
end;

{
 * Decompose_d from FIPS 204 with alpha = 2 * gamma_2:
 *   r mod q = r1 * alpha + r0,  -alpha/2 < r0 <= alpha/2
 * with the special wrap when r - r0 = q - 1.
 * r0 is returned as a signed integer, r1 in its natural non-negative range.
 *}
procedure ZModDsaDecompose(r, alpha: Integer; out r1, r0: Integer);
var
  rp, rr: Integer;
begin
  rp := ZModDsaModQ(r);
  rr := rp mod alpha;
  if rr > (alpha shr 1) then
    Dec(rr, alpha);
  if (rp - rr) = CZModDsaQ - 1 then
  begin
    r1 := 0;
    r0 := rr - 1;
  end
  else
  begin
    r1 := (rp - rr) div alpha;
    r0 := rr;
  end;
end;

function ZModDsaHighBits(r, alpha: Integer): Integer;
var
  r0: Integer;
begin
  ZModDsaDecompose(r, alpha, Result, r0);
end;

function ZModDsaUseHint(h, r, alpha: Integer): Integer;
var
  r1, r0, m: Integer;
begin
  ZModDsaDecompose(r, alpha, r1, r0);
  if h <> 0 then
  begin
    m := (CZModDsaQ - 1) div alpha;
    if r0 > 0 then
      r1 := (r1 + 1) mod m
    else
      r1 := (r1 - 1 + m) mod m;
  end;
  Result := r1;
end;

{
 * True when the centered representative of any coefficient has absolute
 * value >= bound.
 *}
function ZModDsaCheckNormPoly(const f: TZModDsaPoly; bound: Integer): Boolean;
var
  i: Integer;
  v: Int64;
begin
  Result := False;
  for i := 0 to 255 do
  begin
    v := ZModDsaModQ(f[i]);
    if v > (CZModDsaQ - 1) div 2 then
      Dec(v, CZModDsaQ);
    if Abs(v) >= bound then
    begin
      Result := True;
      Exit;
    end;
  end;
end;

function ZModDsaCheckNormVec(const v: TZModDsaVec; count, bound: Integer): Boolean;
var
  i: Integer;
begin
  Result := False;
  for i := 0 to count - 1 do
    if ZModDsaCheckNormPoly(v[i], bound) then
    begin
      Result := True;
      Exit;
    end;
end;

{
 * Little-endian bit packing used by all ML-DSA encodings.
 *}
procedure ZModDsaBitPack(const f: TZModDsaPoly; nBits: Integer; p: PByte);
var
  i, outPos, accBits: Integer;
  acc, mask: UInt64;
begin
  mask := (UInt64(1) shl nBits) - 1;
  acc := 0;
  accBits := 0;
  outPos := 0;
  for i := 0 to 255 do
  begin
    acc := acc or ((UInt64(f[i]) and mask) shl accBits);
    Inc(accBits, nBits);
    while accBits >= 8 do
    begin
      p[outPos] := Byte(acc and $FF);
      Inc(outPos);
      acc := acc shr 8;
      Dec(accBits, 8);
    end;
  end;
  if accBits > 0 then
  begin
    p[outPos] := Byte(acc);
    Inc(outPos);
  end;
end;

procedure ZModDsaBitUnpack(p: PByte; nBits: Integer; var f: TZModDsaPoly);
var
  i, inPos, accBits: Integer;
  acc, mask: UInt64;
begin
  mask := (UInt64(1) shl nBits) - 1;
  acc := 0;
  accBits := 0;
  inPos := 0;
  for i := 0 to 255 do
  begin
    while accBits < nBits do
    begin
      acc := acc or (UInt64(p[inPos]) shl accBits);
      Inc(inPos);
      Inc(accBits, 8);
    end;
    f[i] := Integer(acc and mask);
    acc := acc shr nBits;
    Dec(accBits, nBits);
  end;
end;

{
 * SHAKE256(data, outLen) helper.
 *}
procedure ZModDsaShake256(p: PByte; len, outLen: Integer; outBuf: PByte);
var
  ctx: TZModKeccakCtx;
begin
  ZModKeccakInit(ctx, 136);
  ZModKeccakAbsorb(ctx, p, len);
  ZModKeccakFinalize(ctx, $1F);
  ZModKeccakSqueeze(ctx, outBuf, outLen);
  ZModSecureZero(@ctx, SizeOf(ctx));
end;

procedure ZModDsaShakeStart(var ctx: TZModKeccakCtx; p: PByte; len: Integer);
begin
  ZModKeccakInit(ctx, 136);
  ZModKeccakAbsorb(ctx, p, len);
end;

procedure ZModDsaShakeInit(var ctx: TZModKeccakCtx; p: PByte; len: Integer);
begin
  ZModDsaShakeStart(ctx, p, len);
  ZModKeccakFinalize(ctx, $1F);
end;

function ZModDsaShakeByte(var ctx: TZModKeccakCtx): Byte;
begin
  ZModKeccakSqueeze(ctx, @Result, 1);
end;

{
 * Parameter lookup for ML-DSA-44/65/87.
 *}
function ZModDsaGetParams(Alg: TCryptoAlgId; out P: TZModDsaParams): Boolean;
begin
  Result := True;
  P.d := 13;
  P.sBits := 0;
  case Alg of
    caMLDSA44:
      begin
        P.k := 4; P.l := 4; P.eta := 2; P.tau := 39; P.omega := 80;
        P.gamma1 := 131072; P.gamma2 := 95232; P.cTildeLen := 32;
      end;
    caMLDSA65:
      begin
        P.k := 6; P.l := 5; P.eta := 4; P.tau := 49; P.omega := 55;
        P.gamma1 := 524288; P.gamma2 := 261888; P.cTildeLen := 48;
      end;
    caMLDSA87:
      begin
        P.k := 8; P.l := 7; P.eta := 2; P.tau := 60; P.omega := 75;
        P.gamma1 := 524288; P.gamma2 := 261888; P.cTildeLen := 64;
      end;
  else
    begin
      Result := False;
      Exit;
    end;
  end;
  P.beta := P.tau * P.eta;
  if P.eta = 2 then
    P.sBits := 3
  else
    P.sBits := 4;
  P.sBytes := 32 * P.sBits;
  if P.gamma1 = 131072 then
    P.zBits := 18
  else
    P.zBits := 20;
  P.zBytes := 32 * P.zBits;
  if P.gamma2 = 95232 then
    P.wBits := 6
  else
    P.wBits := 4;
  P.wBytes := 32 * P.wBits;
  P.pkLen := 32 + 320 * P.k;
  P.skLen := 128 + P.sBytes * (P.k + P.l) + 416 * P.k;
  P.sigLen := P.cTildeLen + P.l * P.zBytes + P.omega + P.k;
end;

{
 * ExpandA: A_hat[i][j] = SHAKE128(rho || byte(j) || byte(i)) rejection
 * sampled into 23-bit coefficients strictly below q.
 *}
procedure ZModDsaExpandA(const rho: TZModDsaBytes32; k, l: Integer; var mat: TZModDsaMat);
var
  i, j, count, v: Integer;
  inp: array [0 .. 33] of Byte;
  buf: array [0 .. 2] of Byte;
  ctx: TZModKeccakCtx;
begin
  for i := 0 to k - 1 do
    for j := 0 to l - 1 do
    begin
      Move(rho[0], inp[0], 32);
      inp[32] := Byte(j);
      inp[33] := Byte(i);
      ZModKeccakInit(ctx, 168);
      ZModKeccakAbsorb(ctx, @inp[0], 34);
      ZModKeccakFinalize(ctx, $1F);
      count := 0;
      while count < 256 do
      begin
        ZModKeccakSqueeze(ctx, @buf[0], 3);
        v := Integer(buf[0]) or (Integer(buf[1]) shl 8) or (Integer(buf[2]) shl 16);
        v := v and $7FFFFF;
        if v < CZModDsaQ then
        begin
          mat[i][j][count] := v;
          Inc(count);
        end;
      end;
      ZModSecureZero(@ctx, SizeOf(ctx));
    end;
end;

{
 * SampleBounded for s1/s2: SHAKE256(rhoPrime || LE16(idx)), eta = 2 or 4.
 * Output coefficients are signed in [-eta, eta].
 *}
procedure ZModDsaSampleBounded(const rhoPrime: TZModDsaPrf64; idx: Word;
  eta: Integer; var f: TZModDsaPoly);
var
  inp: array [0 .. 65] of Byte;
  ctx: TZModKeccakCtx;
  count, n: Integer;
  b: Byte;

  procedure AcceptNibble;
  var
    c: Integer;
  begin
    if count >= 256 then
      Exit;
    if eta = 2 then
    begin
      if n < 15 then
      begin
        c := 2 - (n mod 5);
        f[count] := c;
        Inc(count);
      end;
    end
    else
    begin
      if n < 9 then
      begin
        c := 4 - n;
        f[count] := c;
        Inc(count);
      end;
    end;
  end;

begin
  Move(rhoPrime[0], inp[0], 64);
  inp[64] := Byte(idx and $FF);
  inp[65] := Byte((idx shr 8) and $FF);
  ZModDsaShakeInit(ctx, @inp[0], 66);
  count := 0;
  while count < 256 do
  begin
    b := ZModDsaShakeByte(ctx);
    n := Integer(b and $0F);
    AcceptNibble;
    if count < 256 then
    begin
      n := Integer(b shr 4);
      AcceptNibble;
    end;
  end;
  ZModSecureZero(@ctx, SizeOf(ctx));
end;

{
 * SampleMask for y: SHAKE256(rhoPrime || LE16(idx)) expanded to 18 or 20
 * bits per coefficient and mapped to (-gamma_1, gamma_1].
 *}
procedure ZModDsaSampleMask(const rhoPrime: TZModDsaPrf64; idx: Word;
  gamma1: Integer; var f: TZModDsaPoly);
var
  inp: array [0 .. 65] of Byte;
  buf: array [0 .. 639] of Byte;
  raw: TZModDsaPoly;
  bits, totalBytes, i: Integer;
  ctx: TZModKeccakCtx;
begin
  Move(rhoPrime[0], inp[0], 64);
  inp[64] := Byte(idx and $FF);
  inp[65] := Byte((idx shr 8) and $FF);
  if gamma1 = 131072 then
  begin
    bits := 18;
    totalBytes := 576;
  end
  else
  begin
    bits := 20;
    totalBytes := 640;
  end;
  ZModKeccakInit(ctx, 136);
  ZModKeccakAbsorb(ctx, @inp[0], 66);
  ZModKeccakFinalize(ctx, $1F);
  ZModKeccakSqueeze(ctx, @buf[0], totalBytes);
  ZModSecureZero(@ctx, SizeOf(ctx));
  ZModDsaBitUnpack(@buf[0], bits, raw);
  for i := 0 to 255 do
    f[i] := gamma1 - raw[i];
end;

{
 * SampleInBall (FIPS 204 Algorithm 24): produces a polynomial with tau
 * coefficients equal to +/-1.
 *}
procedure ZModDsaSampleInBall(const cTilde: PByte; cTildeLen, tau: Integer;
  var f: TZModDsaPoly);
var
  ctx: TZModKeccakCtx;
  signBuf: array [0 .. 7] of Byte;
  signInt: UInt64;
  i, j: Integer;
  b: Byte;
begin
  ZModDsaShakeInit(ctx, cTilde, cTildeLen);
  ZModKeccakSqueeze(ctx, @signBuf[0], 8);
  signInt := ZModLoadLE64(@signBuf[0]);
  ZModDsaPolyZero(f);
  for i := 256 - tau to 255 do
  begin
    repeat
      b := ZModDsaShakeByte(ctx);
    until Integer(b) <= i;
    j := Integer(b);
    f[i] := f[j];
    if (signInt and 1) <> 0 then
      f[j] := -1
    else
      f[j] := 1;
    signInt := signInt shr 1;
  end;
  ZModSecureZero(@ctx, SizeOf(ctx));
end;

{
 * NTT-domain matrix-vector product: res = mat * vec (k rows, l columns).
 * Every product is reduced before accumulation to stay far inside Int64.
 *}
procedure ZModDsaMatVecNTT(var res: TZModDsaVec; const mat: TZModDsaMat;
  const vec: TZModDsaVec; k, l: Integer);
var
  i, j, c: Integer;
  acc: Int64;
begin
  for i := 0 to k - 1 do
  begin
    for c := 0 to 255 do
      res[i][c] := 0;
    for j := 0 to l - 1 do
      for c := 0 to 255 do
      begin
        acc := (Int64(mat[i][j][c]) * Int64(vec[j][c])) mod CZModDsaQ;
        acc := acc + res[i][c];
        if acc >= CZModDsaQ then
          Dec(acc, CZModDsaQ);
        res[i][c] := Integer(acc);
      end;
  end;
end;

{
 * res[i] = vec[i] * poly (pointwise in the NTT domain) for i in [0, count).
 *}
procedure ZModDsaScaleVecNTT(var res: TZModDsaVec; const vec: TZModDsaVec;
  const poly: TZModDsaPoly; count: Integer);
var
  i, c: Integer;
begin
  for i := 0 to count - 1 do
    for c := 0 to 255 do
      res[i][c] := Integer(Int64(vec[i][c]) * Int64(poly[c]) mod CZModDsaQ);
end;

procedure ZModDsaPackT1(const v: TZModDsaVec; k: Integer; p: PByte);
var
  i: Integer;
begin
  for i := 0 to k - 1 do
    ZModDsaBitPack(v[i], 10, p + i * 320);
end;

procedure ZModDsaUnpackT1(p: PByte; k: Integer; var v: TZModDsaVec);
var
  i: Integer;
begin
  for i := 0 to k - 1 do
    ZModDsaBitUnpack(p + i * 320, 10, v[i]);
end;

procedure ZModDsaPackT0(const v: TZModDsaVec; k: Integer; p: PByte);
var
  i, c: Integer;
  tmp: TZModDsaPoly;
begin
  for i := 0 to k - 1 do
  begin
    for c := 0 to 255 do
      tmp[c] := (1 shl 12) - v[i][c];
    ZModDsaBitPack(tmp, 13, p + i * 416);
  end;
end;

procedure ZModDsaUnpackT0(p: PByte; k: Integer; var v: TZModDsaVec);
var
  i, c: Integer;
  tmp: TZModDsaPoly;
begin
  for i := 0 to k - 1 do
  begin
    ZModDsaBitUnpack(p + i * 416, 13, tmp);
    for c := 0 to 255 do
      v[i][c] := (1 shl 12) - tmp[c];
  end;
end;

procedure ZModDsaPackS(const v: TZModDsaVec; count, eta: Integer; p: PByte);
var
  i, c, bits, bytes: Integer;
  tmp: TZModDsaPoly;
begin
  if eta = 2 then
    bits := 3
  else
    bits := 4;
  bytes := 32 * bits;
  for i := 0 to count - 1 do
  begin
    for c := 0 to 255 do
      tmp[c] := eta - v[i][c];
    ZModDsaBitPack(tmp, bits, p + i * bytes);
  end;
end;

procedure ZModDsaUnpackS(p: PByte; count, eta: Integer; var v: TZModDsaVec);
var
  i, c, bits, bytes: Integer;
  tmp: TZModDsaPoly;
begin
  if eta = 2 then
    bits := 3
  else
    bits := 4;
  bytes := 32 * bits;
  for i := 0 to count - 1 do
  begin
    ZModDsaBitUnpack(p + i * bytes, bits, tmp);
    for c := 0 to 255 do
      v[i][c] := eta - tmp[c];
  end;
end;

procedure ZModDsaPackZ(const v: TZModDsaVec; count, gamma1: Integer; p: PByte);
var
  i, c, bits, bytes, val: Integer;
  tmp: TZModDsaPoly;
begin
  if gamma1 = 131072 then
    bits := 18
  else
    bits := 20;
  bytes := 32 * bits;
  for i := 0 to count - 1 do
  begin
    for c := 0 to 255 do
    begin
      val := gamma1 - v[i][c];
      if val < 0 then
        Inc(val, CZModDsaQ);
      tmp[c] := val;
    end;
    ZModDsaBitPack(tmp, bits, p + i * bytes);
  end;
end;

procedure ZModDsaUnpackZ(p: PByte; count, gamma1: Integer; var v: TZModDsaVec);
var
  i, c, bits, bytes, val: Integer;
  tmp: TZModDsaPoly;
begin
  if gamma1 = 131072 then
    bits := 18
  else
    bits := 20;
  bytes := 32 * bits;
  for i := 0 to count - 1 do
  begin
    ZModDsaBitUnpack(p + i * bytes, bits, tmp);
    for c := 0 to 255 do
    begin
      val := gamma1 - tmp[c];
      if val < 0 then
        Inc(val, CZModDsaQ);
      v[i][c] := val;
    end;
  end;
end;

procedure ZModDsaPackW(const v: TZModDsaVec; count, wBits: Integer; p: PByte);
var
  i, bytes: Integer;
begin
  bytes := 32 * wBits;
  for i := 0 to count - 1 do
    ZModDsaBitPack(v[i], wBits, p + i * bytes);
end;

{
 * KeyGen_internal from a 32-byte seed zeta (FIPS 204 Algorithm 6).
 *}
procedure ZModDsaKeyGenInternal(Alg: TCryptoAlgId; const zeta: TZModDsaBytes32;
  out pk, sk: TBytes);
var
  P: TZModDsaParams;
  rho: TZModDsaBytes32;
  rhoPrime: TZModDsaPrf64;
  keyBytes: TZModDsaBytes32;
  tr: TZModDsaPrf64;
  matA: TZModDsaMat;
  s1, s2, s1Hat, t, t1, t0: TZModDsaVec;
  seedIn: array [0 .. 33] of Byte;
  seedOut: array [0 .. 127] of Byte;
  i, c, r, r0, off: Integer;
begin
  pk := nil;
  sk := nil;
  if not ZModDsaGetParams(Alg, P) then
    Exit;
  Move(zeta[0], seedIn[0], 32);
  seedIn[32] := Byte(P.k);
  seedIn[33] := Byte(P.l);
  ZModDsaShake256(@seedIn[0], 34, 128, @seedOut[0]);
  Move(seedOut[0], rho[0], 32);
  Move(seedOut[32], rhoPrime[0], 64);
  Move(seedOut[96], keyBytes[0], 32);

  ZModDsaExpandA(rho, P.k, P.l, matA);
  for i := 0 to P.l - 1 do
    ZModDsaSampleBounded(rhoPrime, Word(i), P.eta, s1[i]);
  for i := 0 to P.k - 1 do
    ZModDsaSampleBounded(rhoPrime, Word(P.l + i), P.eta, s2[i]);

  for i := 0 to P.l - 1 do
  begin
    s1Hat[i] := s1[i];
    ZModDsaNTT(s1Hat[i]);
  end;
  ZModDsaMatVecNTT(t, matA, s1Hat, P.k, P.l);
  for i := 0 to P.k - 1 do
  begin
    ZModDsaInvNTT(t[i]);
    ZModDsaPolyAddMod(t[i], s2[i]);
  end;
  for i := 0 to P.k - 1 do
    for c := 0 to 255 do
    begin
      r := ZModDsaModQ(t[i][c]);
      r0 := r mod 8192;
      if r0 > 4096 then
        Dec(r0, 8192);
      t0[i][c] := r0;
      t1[i][c] := (r - r0) div 8192;
    end;

  SetLength(pk, P.pkLen);
  FillChar(pk[0], P.pkLen, 0);
  Move(rho[0], pk[0], 32);
  ZModDsaPackT1(t1, P.k, @pk[32]);
  ZModDsaShake256(@pk[0], P.pkLen, 64, @tr[0]);

  SetLength(sk, P.skLen);
  FillChar(sk[0], P.skLen, 0);
  Move(rho[0], sk[0], 32);
  Move(keyBytes[0], sk[32], 32);
  Move(tr[0], sk[64], 64);
  off := 128;
  ZModDsaPackS(s1, P.l, P.eta, @sk[off]);
  Inc(off, P.sBytes * P.l);
  ZModDsaPackS(s2, P.k, P.eta, @sk[off]);
  Inc(off, P.sBytes * P.k);
  ZModDsaPackT0(t0, P.k, @sk[off]);

  ZModSecureZero(@s1[0], SizeOf(s1));
  ZModSecureZero(@s2[0], SizeOf(s2));
  ZModSecureZero(@rhoPrime[0], SizeOf(rhoPrime));
  ZModSecureZero(@keyBytes[0], SizeOf(keyBytes));
end;

{
 * Sign_internal (FIPS 204 Algorithm 7).  msg is the raw message M and is
 * wrapped with the empty-context prefix 0x00 0x00 inside this routine.
 * sig is left empty on failure.
 *}
function ZModDsaSignInternal(Alg: TCryptoAlgId; const sk, msg, rnd: TBytes;
  out sig: TBytes): Boolean;
var
  P: TZModDsaParams;
  rho: TZModDsaBytes32;
  keyBytes: TZModDsaBytes32;
  tr, mu, rhoPrime: TZModDsaPrf64;
  matA: TZModDsaMat;
  s1, s2, t0, s1Hat, s2Hat, t0Hat, y, yHat, wHat, w1, cS1, z, cS2: TZModDsaVec;
  wMinusCS2, cT0, hVec: TZModDsaVec;
  cPoly, cHat, tmpPoly: TZModDsaPoly;
  ctx: TZModKeccakCtx;
  w1Bytes: TBytes;
  cTildeBuf: array [0 .. 63] of Byte;
  muIn: array [0 .. 127] of Byte;
  alpha, off, i, c, attempt, kappa, r1, r0, hintCount, hOff, pos: Integer;
  rPlus, negT0, rShift, rz: Integer;
  reject: Boolean;
  twoZeros: array [0 .. 1] of Byte;
begin
  sig := nil;
  Result := False;
  if not ZModDsaGetParams(Alg, P) then
    Exit;
  if (Length(sk) <> P.skLen) or (Length(rnd) <> 32) then
    Exit;
  Move(sk[0], rho[0], 32);
  Move(sk[32], keyBytes[0], 32);
  Move(sk[64], tr[0], 64);
  off := 128;
  ZModDsaUnpackS(@sk[off], P.l, P.eta, s1);
  Inc(off, P.sBytes * P.l);
  ZModDsaUnpackS(@sk[off], P.k, P.eta, s2);
  Inc(off, P.sBytes * P.k);
  ZModDsaUnpackT0(@sk[off], P.k, t0);

  for i := 0 to P.l - 1 do
  begin
    s1Hat[i] := s1[i];
    ZModDsaNTT(s1Hat[i]);
  end;
  for i := 0 to P.k - 1 do
  begin
    s2Hat[i] := s2[i];
    ZModDsaNTT(s2Hat[i]);
    t0Hat[i] := t0[i];
    ZModDsaNTT(t0Hat[i]);
  end;
  ZModDsaExpandA(rho, P.k, P.l, matA);

  { mu = SHAKE256(tr || 0x00 || 0x00 || msg, 64). }
  twoZeros[0] := 0;
  twoZeros[1] := 0;
  ZModDsaShakeStart(ctx, @tr[0], 64);
  ZModKeccakAbsorb(ctx, @twoZeros[0], 2);
  if Length(msg) > 0 then
    ZModKeccakAbsorb(ctx, @msg[0], Length(msg));
  ZModKeccakFinalize(ctx, $1F);
  ZModKeccakSqueeze(ctx, @mu[0], 64);
  ZModSecureZero(@ctx, SizeOf(ctx));

  { rho_prime = SHAKE256(key || rnd || mu, 64). }
  Move(keyBytes[0], muIn[0], 32);
  Move(rnd[0], muIn[32], 32);
  Move(mu[0], muIn[64], 64);
  ZModDsaShake256(@muIn[0], 128, 64, @rhoPrime[0]);
  ZModSecureZero(@muIn[0], SizeOf(muIn));

  alpha := P.gamma2 * 2;
  SetLength(w1Bytes, P.k * P.wBytes);
  kappa := 0;
  for attempt := 1 to 10000 do
  begin
    for i := 0 to P.l - 1 do
      ZModDsaSampleMask(rhoPrime, Word(kappa + i), P.gamma1, y[i]);
    Inc(kappa, P.l);
    for i := 0 to P.l - 1 do
    begin
      yHat[i] := y[i];
      ZModDsaNTT(yHat[i]);
    end;
    ZModDsaMatVecNTT(wHat, matA, yHat, P.k, P.l);
    for i := 0 to P.k - 1 do
    begin
      ZModDsaInvNTT(wHat[i]);
      w1[i] := wHat[i];
      for c := 0 to 255 do
        w1[i][c] := ZModDsaHighBits(wHat[i][c], alpha);
    end;
    FillChar(w1Bytes[0], Length(w1Bytes), 0);
    ZModDsaPackW(w1, P.k, P.wBits, @w1Bytes[0]);

    { c_tilde = SHAKE256(mu || w1_bytes, cTildeLen). }
    ZModDsaShakeStart(ctx, @mu[0], 64);
    ZModKeccakAbsorb(ctx, @w1Bytes[0], Length(w1Bytes));
    ZModKeccakFinalize(ctx, $1F);
    ZModKeccakSqueeze(ctx, @cTildeBuf[0], P.cTildeLen);
    ZModSecureZero(@ctx, SizeOf(ctx));

    ZModDsaSampleInBall(@cTildeBuf[0], P.cTildeLen, P.tau, cPoly);
    cHat := cPoly;
    ZModDsaNTT(cHat);

    for i := 0 to P.l - 1 do
    begin
      ZModDsaPolyMulNTT(cS1[i], s1Hat[i], cHat);
      ZModDsaInvNTT(cS1[i]);
      z[i] := y[i];
      ZModDsaPolyAddMod(z[i], cS1[i]);
    end;
    if ZModDsaCheckNormVec(z, P.l, P.gamma1 - P.beta) then
      Continue;

    for i := 0 to P.k - 1 do
    begin
      ZModDsaPolyMulNTT(cS2[i], s2Hat[i], cHat);
      ZModDsaInvNTT(cS2[i]);
      wMinusCS2[i] := wHat[i];
      ZModDsaPolySubMod(wMinusCS2[i], cS2[i]);
    end;
    reject := False;
    for i := 0 to P.k - 1 do
    begin
      for c := 0 to 255 do
      begin
        ZModDsaDecompose(wMinusCS2[i][c], alpha, r1, r0);
        if Abs(r0) >= (P.gamma2 - P.beta) then
        begin
          reject := True;
          Break;
        end;
      end;
      if reject then
        Break;
    end;
    if reject then
      Continue;

    for i := 0 to P.k - 1 do
    begin
      ZModDsaPolyMulNTT(cT0[i], t0Hat[i], cHat);
      ZModDsaInvNTT(cT0[i]);
    end;
    if ZModDsaCheckNormVec(cT0, P.k, P.gamma2) then
      Continue;

    hintCount := 0;
    for i := 0 to P.k - 1 do
      for c := 0 to 255 do
      begin
        rz := wMinusCS2[i][c];
        rPlus := ZModDsaModQ(Int64(rz) + Int64(cT0[i][c]));
        negT0 := ZModDsaModQ(-Int64(cT0[i][c]));
        rShift := ZModDsaModQ(Int64(rPlus) + Int64(negT0));
        if ZModDsaHighBits(rPlus, alpha) <> ZModDsaHighBits(rShift, alpha) then
        begin
          hVec[i][c] := 1;
          Inc(hintCount);
        end
        else
          hVec[i][c] := 0;
      end;
    if hintCount > P.omega then
      Continue;

    SetLength(sig, P.sigLen);
    FillChar(sig[0], P.sigLen, 0);
    Move(cTildeBuf[0], sig[0], P.cTildeLen);
    ZModDsaPackZ(z, P.l, P.gamma1, @sig[P.cTildeLen]);
    hOff := P.cTildeLen + P.l * P.zBytes;
    pos := 0;
    for i := 0 to P.k - 1 do
    begin
      for c := 0 to 255 do
        if hVec[i][c] = 1 then
        begin
          sig[hOff + pos] := Byte(c);
          Inc(pos);
        end;
      sig[hOff + P.omega + i] := Byte(pos);
    end;
    ZModSecureZero(@s1Hat[0], SizeOf(s1Hat));
    ZModSecureZero(@s2Hat[0], SizeOf(s2Hat));
    ZModSecureZero(@t0Hat[0], SizeOf(t0Hat));
    ZModSecureZero(@y[0], SizeOf(y));
    ZModSecureZero(@rhoPrime[0], SizeOf(rhoPrime));
    ZModSecureZero(@keyBytes[0], SizeOf(keyBytes));
    Result := True;
    Exit;
  end;
end;

{
 * Verify_internal (FIPS 204 Algorithm 8).  msg is the raw message M and is
 * wrapped with the empty-context prefix 0x00 0x00.
 *}
function ZModDsaVerifyInternal(Alg: TCryptoAlgId; const pk, msg, sig: TBytes): Boolean;
var
  P: TZModDsaParams;
  rho: TZModDsaBytes32;
  tr, mu: TZModDsaPrf64;
  matA: TZModDsaMat;
  t1, z, zHat, t1Hat, az, t1c, wHat, wPrime: TZModDsaVec;
  hVec: TZModDsaVec;
  cPoly, cHat: TZModDsaPoly;
  offsets: array [0 .. 8] of Integer;
  cTildeBuf, cTilde2: array [0 .. 63] of Byte;
  w1Bytes: TBytes;
  twoZeros: array [0 .. 1] of Byte;
  ctx: TZModKeccakCtx;
  alpha, i, c, j, hOff, posIdx, prev: Integer;
  ok: Boolean;
begin
  Result := False;
  if not ZModDsaGetParams(Alg, P) then
    Exit;
  if (Length(pk) <> P.pkLen) or (Length(sig) <> P.sigLen) then
    Exit;
  Move(pk[0], rho[0], 32);
  ZModDsaUnpackT1(@pk[32], P.k, t1);
  Move(sig[0], cTildeBuf[0], P.cTildeLen);
  ZModDsaUnpackZ(@sig[P.cTildeLen], P.l, P.gamma1, z);

  { Hint vector validation and unpacking. }
  hOff := P.cTildeLen + P.l * P.zBytes;
  offsets[0] := 0;
  for i := 0 to P.k - 1 do
    offsets[i + 1] := Integer(sig[hOff + P.omega + i]);
  for i := 0 to P.k - 1 do
    if offsets[i] > offsets[i + 1] then
      Exit;
  if offsets[P.k] > P.omega then
    Exit;
  for j := offsets[P.k] to P.omega - 1 do
    if sig[hOff + j] <> 0 then
      Exit;
  for i := 0 to P.k - 1 do
  begin
    ZModDsaPolyZero(hVec[i]);
    prev := -1;
    for j := offsets[i] to offsets[i + 1] - 1 do
    begin
      posIdx := Integer(sig[hOff + j]);
      if (j > offsets[i]) and (posIdx <= prev) then
        Exit;
      hVec[i][posIdx] := 1;
      prev := posIdx;
    end;
  end;
  if offsets[P.k] > P.omega then
    Exit;

  if ZModDsaCheckNormVec(z, P.l, P.gamma1 - P.beta) then
    Exit;

  ZModDsaExpandA(rho, P.k, P.l, matA);
  ZModDsaShake256(@pk[0], P.pkLen, 64, @tr[0]);
  twoZeros[0] := 0;
  twoZeros[1] := 0;
  ZModDsaShakeStart(ctx, @tr[0], 64);
  ZModKeccakAbsorb(ctx, @twoZeros[0], 2);
  if Length(msg) > 0 then
    ZModKeccakAbsorb(ctx, @msg[0], Length(msg));
  ZModKeccakFinalize(ctx, $1F);
  ZModKeccakSqueeze(ctx, @mu[0], 64);
  ZModSecureZero(@ctx, SizeOf(ctx));

  ZModDsaSampleInBall(@cTildeBuf[0], P.cTildeLen, P.tau, cPoly);
  cHat := cPoly;
  ZModDsaNTT(cHat);

  for i := 0 to P.l - 1 do
  begin
    zHat[i] := z[i];
    ZModDsaNTT(zHat[i]);
  end;
  for i := 0 to P.k - 1 do
  begin
    t1Hat[i] := t1[i];
    ZModDsaPolyScale(t1Hat[i], 1 shl P.d);
    ZModDsaNTT(t1Hat[i]);
  end;
  ZModDsaMatVecNTT(az, matA, zHat, P.k, P.l);
  ZModDsaScaleVecNTT(t1c, t1Hat, cHat, P.k);
  for i := 0 to P.k - 1 do
  begin
    for c := 0 to 255 do
      wHat[i][c] := ZModDsaModQ(Int64(az[i][c]) - Int64(t1c[i][c]));
    ZModDsaInvNTT(wHat[i]);
  end;

  alpha := P.gamma2 * 2;
  for i := 0 to P.k - 1 do
    for c := 0 to 255 do
      wPrime[i][c] := ZModDsaUseHint(hVec[i][c], wHat[i][c], alpha);

  SetLength(w1Bytes, P.k * P.wBytes);
  FillChar(w1Bytes[0], Length(w1Bytes), 0);
  ZModDsaPackW(wPrime, P.k, P.wBits, @w1Bytes[0]);

  ZModDsaShakeStart(ctx, @mu[0], 64);
  ZModKeccakAbsorb(ctx, @w1Bytes[0], Length(w1Bytes));
  ZModKeccakFinalize(ctx, $1F);
  ZModKeccakSqueeze(ctx, @cTilde2[0], P.cTildeLen);
  ZModSecureZero(@ctx, SizeOf(ctx));

  ok := ZModConstTimeEq(@cTildeBuf[0], @cTilde2[0], P.cTildeLen);
  Result := ok;
end;

class function TModernCrypto.MLDSA_KeyGen(Alg: TCryptoAlgId; out PK, SK: TBytes): Boolean;
var
  zeta: TZModDsaBytes32;
  P: TZModDsaParams;
  rnd: TBytes;
begin
  PK := nil;
  SK := nil;
  Result := False;
  if not ZModDsaGetParams(Alg, P) then
    Exit;
  rnd := SecureRandom(32);
  Move(rnd[0], zeta[0], 32);
  ZModDsaKeyGenInternal(Alg, zeta, PK, SK);
  ZModSecureZero(@zeta[0], SizeOf(zeta));
  Result := (Length(PK) = P.pkLen) and (Length(SK) = P.skLen);
end;

class function TModernCrypto.MLDSA_KeyGen_Seed(Alg: TCryptoAlgId; const Seed: TBytes;
  out PK, SK: TBytes): Boolean;
var
  zeta: TZModDsaBytes32;
  P: TZModDsaParams;
begin
  PK := nil;
  SK := nil;
  Result := False;
  if not ZModDsaGetParams(Alg, P) then
    Exit;
  if Length(Seed) <> 32 then
    Exit;
  Move(Seed[0], zeta[0], 32);
  ZModDsaKeyGenInternal(Alg, zeta, PK, SK);
  ZModSecureZero(@zeta[0], SizeOf(zeta));
  Result := (Length(PK) = P.pkLen) and (Length(SK) = P.skLen);
end;

class function TModernCrypto.MLDSA_Sign(Alg: TCryptoAlgId; const SK, Msg: TBytes;
  out Sig: TBytes): Boolean;
var
  rnd: TBytes;
begin
  rnd := SecureRandom(32);
  Result := ZModDsaSignInternal(Alg, SK, Msg, rnd, Sig);
  ZModSecureZero(@rnd[0], Length(rnd));
end;

class function TModernCrypto.MLDSA_Sign_Deterministic(Alg: TCryptoAlgId;
  const SK, Msg: TBytes; out Sig: TBytes): Boolean;
var
  rnd: TBytes;
begin
  SetLength(rnd, 32);
  FillChar(rnd[0], 32, 0);
  Result := ZModDsaSignInternal(Alg, SK, Msg, rnd, Sig);
end;

class function TModernCrypto.MLDSA_Sign_Internal(Alg: TCryptoAlgId;
  const SK, Msg, Rnd: TBytes; out Sig: TBytes): Boolean;
begin
  Sig := nil;
  if Length(Rnd) <> 32 then
  begin
    Result := False;
    Exit;
  end;
  Result := ZModDsaSignInternal(Alg, SK, Msg, Rnd, Sig);
end;

class function TModernCrypto.MLDSA_Verify(Alg: TCryptoAlgId;
  const PK, Msg, Sig: TBytes): Boolean;
begin
  Result := ZModDsaVerifyInternal(Alg, PK, Msg, Sig);
end;