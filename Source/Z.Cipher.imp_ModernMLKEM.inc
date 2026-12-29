{
 * ============================================================================
 * Z.Cipher.imp_ModernMLKEM.inc
 *
 * ML-KEM (FIPS 203) over the module lattice R_q = Z_q[X]/(X^256 + 1) with
 * q = 3329.  Implements ML-KEM-512, ML-KEM-768 and ML-KEM-1024:
 *   - KeyGen_internal(d, z)  (Algorithm 16)
 *   - Encaps_internal(ek, m) (Algorithm 17)
 *   - Decaps(dk, c)          (Algorithm 18) with implicit rejection
 *
 * The code follows the FIPS 203 algorithms directly and uses the streaming
 * Keccak implementation from ModernBase for SHA3-256/512 and SHAKE128/256.
 * ============================================================================
 *}

type
  TZModKemPoly = array [0 .. 255] of Integer;
  TZModKemPolyVec = array [0 .. 3] of TZModKemPoly;
  TZModKemMat = array [0 .. 3, 0 .. 3] of TZModKemPoly;
  TZModKemBytes32 = array [0 .. 31] of Byte;
  TZModKemBytes64 = array [0 .. 63] of Byte;
  TZModKemPrfBuf = array [0 .. 191] of Byte;

const
  CZModKemQ = 3329;

{
 * Reduce any signed integer into [0, q).
 *}
function ZModKemModQ(x: Integer): Integer; inline;
begin
  x := x mod CZModKemQ;
  if x < 0 then
    Inc(x, CZModKemQ);
  Result := x;
end;

{
 * Modular exponentiation with a 32-bit modulus (operands below 2^31).
 *}
function ZModKemPowMod(base, exp, m: Integer): Integer;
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

{
 * 7-bit reversal used by the FIPS 203 NTT and multiplication tables.
 *}
function ZModKemBitRev7(x: Integer): Integer;
var
  i: Integer;
begin
  Result := 0;
  for i := 0 to 6 do
  begin
    Result := (Result shl 1) or (x and 1);
    x := x shr 1;
  end;
end;

{
 * zeta_k = 17^BitRev7(k) mod q (17 is the primitive 256-th root of unity).
 *}
function ZModKemZeta(k: Integer): Integer; inline;
begin
  Result := ZModKemPowMod(17, ZModKemBitRev7(k), CZModKemQ);
end;

{
 * In-place forward NTT (Cooley-Tukey, output in bit-reversed order).
 *}
procedure ZModKemNTT(var f: TZModKemPoly);
var
  k, len, start, j, zeta, t, u: Integer;
begin
  k := 1;
  len := 128;
  while len >= 2 do
  begin
    start := 0;
    while start < 256 do
    begin
      zeta := ZModKemZeta(k);
      Inc(k);
      for j := start to start + len - 1 do
      begin
        t := (zeta * f[j + len]) mod CZModKemQ;
        u := f[j] + t;
        if u >= CZModKemQ then
          Dec(u, CZModKemQ);
        f[j + len] := f[j] - t;
        if f[j + len] < 0 then
          Inc(f[j + len], CZModKemQ);
        f[j] := u;
      end;
      Inc(start, len * 2);
    end;
    len := len shr 1;
  end;
end;

{
 * In-place inverse NTT (Gentleman-Sande, input in bit-reversed order).
 * Includes the final multiplication by 128^-1 = 3303 mod q.
 *}
procedure ZModKemInvNTT(var f: TZModKemPoly);
var
  k, len, start, j, zeta, t, u, v: Integer;
begin
  k := 127;
  len := 2;
  while len <= 128 do
  begin
    start := 0;
    while start < 256 do
    begin
      zeta := ZModKemZeta(k);
      Dec(k);
      for j := start to start + len - 1 do
      begin
        t := f[j];
        u := t + f[j + len];
        if u >= CZModKemQ then
          Dec(u, CZModKemQ);
        v := f[j + len] - t;
        if v < 0 then
          Inc(v, CZModKemQ);
        f[j] := u;
        f[j + len] := (v * zeta) mod CZModKemQ;
      end;
      Inc(start, len * 2);
    end;
    len := len shl 1;
  end;
  for j := 0 to 255 do
    f[j] := (f[j] * 3303) mod CZModKemQ;
end;

{
 * Polynomial addition: a := (a + b) mod q.
 *}
procedure ZModKemPolyAdd(var a: TZModKemPoly; const b: TZModKemPoly);
var
  i: Integer;
begin
  for i := 0 to 255 do
  begin
    Inc(a[i], b[i]);
    if a[i] >= CZModKemQ then
      Dec(a[i], CZModKemQ);
  end;
end;

{
 * Polynomial subtraction: a := (a - b) mod q.
 *}
procedure ZModKemPolySub(var a: TZModKemPoly; const b: TZModKemPoly);
var
  i: Integer;
begin
  for i := 0 to 255 do
  begin
    Dec(a[i], b[i]);
    if a[i] < 0 then
      Inc(a[i], CZModKemQ);
  end;
end;

{
 * Multiplication of two polynomials in the NTT domain.
 * For each pair of degree-1 factors the product uses the precomputed root
 * zeta_64+i and its negation for the odd-indexed factor.
 *}
procedure ZModKemPolyMul(var res: TZModKemPoly; const a, b: TZModKemPoly);
var
  i, pos, z1, z2, a0, a1, a2, a3, b0, b1, b2, b3: Integer;
  r0, r1, r2, r3: Integer;
begin
  for i := 0 to 63 do
  begin
    pos := i * 4;
    z1 := ZModKemZeta(64 + i);
    z2 := CZModKemQ - z1;
    a0 := a[pos]; a1 := a[pos + 1]; a2 := a[pos + 2]; a3 := a[pos + 3];
    b0 := b[pos]; b1 := b[pos + 1]; b2 := b[pos + 2]; b3 := b[pos + 3];
    r0 := ((a0 * b0) mod CZModKemQ + (((z1 * a1) mod CZModKemQ) * b1) mod CZModKemQ) mod CZModKemQ;
    r1 := ((a1 * b0) mod CZModKemQ + (a0 * b1) mod CZModKemQ) mod CZModKemQ;
    r2 := ((a2 * b2) mod CZModKemQ + (((z2 * a3) mod CZModKemQ) * b3) mod CZModKemQ) mod CZModKemQ;
    r3 := ((a3 * b2) mod CZModKemQ + (a2 * b3) mod CZModKemQ) mod CZModKemQ;
    res[pos] := r0;
    res[pos + 1] := r1;
    res[pos + 2] := r2;
    res[pos + 3] := r3;
  end;
end;

{
 * SHAKE256(seed || counter) squeezed to 64 * eta bytes (PRF_eta).
 *}
procedure ZModKemPRF(eta: Integer; const seed: TZModKemBytes32; counter: Byte;
  var outBuf: TZModKemPrfBuf);
var
  ctx: TZModKeccakCtx;
  inp: array [0 .. 32] of Byte;
begin
  Move(seed[0], inp[0], 32);
  inp[32] := counter;
  ZModKeccakInit(ctx, 136);
  ZModKeccakAbsorb(ctx, @inp[0], 33);
  ZModKeccakFinalize(ctx, $1F);
  ZModKeccakSqueeze(ctx, @outBuf[0], 64 * eta);
  ZModSecureZero(@ctx, SizeOf(ctx));
end;

{
 * Centered binomial distribution sampling (Algorithm 2):
 * each coefficient is (sum of eta bits) - (sum of next eta bits) mod q.
 *}
procedure ZModKemCBD(var f: TZModKemPoly; const p: PByte; eta: Integer);
var
  i, j, baseBit, bit, a, b, v: Integer;
begin
  for i := 0 to 255 do
  begin
    a := 0;
    b := 0;
    baseBit := 2 * eta * i;
    for j := 0 to eta - 1 do
    begin
      bit := baseBit + j;
      if ((p[bit shr 3] shr (bit and 7)) and 1) <> 0 then
        Inc(a);
      bit := baseBit + eta + j;
      if ((p[bit shr 3] shr (bit and 7)) and 1) <> 0 then
        Inc(b);
    end;
    v := a - b;
    if v < 0 then
      Inc(v, CZModKemQ);
    f[i] := v;
  end;
end;

{
 * SampleNTT from SHAKE128(rho || first || second), rejection sampling from
 * 12-bit candidates strictly below q.
 *}
procedure ZModKemSampleNTT(const rho: TZModKemBytes32; first, second: Byte;
  var f: TZModKemPoly);
var
  ctx: TZModKeccakCtx;
  inp: array [0 .. 33] of Byte;
  buf: array [0 .. 2] of Byte;
  j, d1, d2: Integer;
begin
  Move(rho[0], inp[0], 32);
  inp[32] := first;
  inp[33] := second;
  ZModKeccakInit(ctx, 168);
  ZModKeccakAbsorb(ctx, @inp[0], 34);
  ZModKeccakFinalize(ctx, $1F);
  j := 0;
  while j < 256 do
  begin
    ZModKeccakSqueeze(ctx, @buf[0], 3);
    d1 := buf[0] + ((buf[1] and $0F) shl 8);
    d2 := (buf[1] shr 4) + (buf[2] shl 4);
    if d1 < CZModKemQ then
    begin
      f[j] := d1;
      Inc(j);
      if j = 256 then
        Break;
    end;
    if d2 < CZModKemQ then
    begin
      f[j] := d2;
      Inc(j);
    end;
  end;
  ZModSecureZero(@ctx, SizeOf(ctx));
end;

{
 * ByteEncode_d from FIPS 203 Algorithm 5: little-endian bit packing.
 * Coefficients must already be in [0, 2^d).
 *}
procedure ZModKemEncode(const f: TZModKemPoly; d: Integer; p: PByte);
var
  i, outPos, accBits: Integer;
  acc: UInt64;
begin
  acc := 0;
  accBits := 0;
  outPos := 0;
  for i := 0 to 255 do
  begin
    acc := acc or (UInt64(f[i]) shl accBits);
    Inc(accBits, d);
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

{
 * ByteDecode_d from FIPS 203 Algorithm 6.  For d = 12 the value is reduced
 * modulo q, which also makes canonical-encoding validation possible by
 * re-encoding and comparing bytes.
 *}
procedure ZModKemDecode(const p: PByte; d: Integer; var f: TZModKemPoly);
var
  i, inPos, accBits, v: Integer;
  acc, mask: UInt64;
begin
  mask := (UInt64(1) shl d) - 1;
  acc := 0;
  accBits := 0;
  inPos := 0;
  for i := 0 to 255 do
  begin
    while accBits < d do
    begin
      acc := acc or (UInt64(p[inPos]) shl accBits);
      Inc(inPos);
      Inc(accBits, 8);
    end;
    v := Integer(acc and mask);
    acc := acc shr d;
    Dec(accBits, d);
    if d = 12 then
      v := v mod CZModKemQ;
    f[i] := v;
  end;
end;

{
 * Compress_d(x) = round((2^d / q) * x) mod 2^d.
 *}
procedure ZModKemCompress(var f: TZModKemPoly; d: Integer);
var
  i, t: Integer;
begin
  t := 1 shl d;
  for i := 0 to 255 do
    f[i] := (((t * f[i]) + 1664) div CZModKemQ) and (t - 1);
end;

{
 * Decompress_d(x) = round((q / 2^d) * x).
 *}
procedure ZModKemDecompress(var f: TZModKemPoly; d: Integer);
var
  i, t: Integer;
begin
  t := 1 shl (d - 1);
  for i := 0 to 255 do
    f[i] := (CZModKemQ * f[i] + t) shr d;
end;

{
 * Parameter lookup for the three FIPS 203 parameter sets.
 *}
function ZModKemGetParams(Alg: TCryptoAlgId; out k, eta1, eta2, du, dv: Integer): Boolean;
begin
  Result := True;
  case Alg of
    caMLKEM512:
      begin
        k := 2; eta1 := 3; eta2 := 2; du := 10; dv := 4;
      end;
    caMLKEM768:
      begin
        k := 3; eta1 := 2; eta2 := 2; du := 10; dv := 4;
      end;
    caMLKEM1024:
      begin
        k := 4; eta1 := 2; eta2 := 2; du := 11; dv := 5;
      end;
  else
    begin
      k := 0; eta1 := 0; eta2 := 0; du := 0; dv := 0;
      Result := False;
    end;
  end;
end;

{
 * G(x) = SHA3-512(x), split into two 32-byte halves.
 *}
procedure ZModKemG(p: PByte; len: Integer; out a, b: TZModKemBytes32);
var
  d: TZModKemBytes64;
begin
  ZModSHA3_Hash(72, 64, $06, p, len, @d[0]);
  Move(d[0], a[0], 32);
  Move(d[32], b[0], 32);
  ZModSecureZero(@d, SizeOf(d));
end;

{
 * H(x) = SHA3-256(x).
 *}
procedure ZModKemH(p: PByte; len: Integer; out d: TZModKemBytes32);
begin
  ZModSHA3_Hash(136, 32, $06, p, len, @d[0]);
end;

{
 * Canonical encoding (modulus) check for an encapsulation key:
 * ByteEncode_12(ByteDecode_12(ek[0:384k])) must equal the input bytes.
 *}
function ZModKemCheckPK(k: Integer; const pk: TBytes): Boolean;
var
  i, j: Integer;
  f: TZModKemPoly;
  buf: array [0 .. 383] of Byte;
begin
  Result := False;
  if Length(pk) <> 384 * k + 32 then
    Exit;
  for i := 0 to k - 1 do
  begin
    ZModKemDecode(@pk[i * 384], 12, f);
    FillChar(buf, 384, 0);
    ZModKemEncode(f, 12, @buf[0]);
    for j := 0 to 383 do
      if buf[j] <> pk[i * 384 + j] then
        Exit;
  end;
  Result := True;
end;

{
 * K-PKE.Encrypt (FIPS 203 Algorithm 14).
 * Assumes pk has already passed the type and modulus checks.
 *}
procedure ZModKemKPKEEncrypt(k, eta1, eta2, du, dv: Integer; const pk: TBytes;
  const m: TZModKemBytes32; const r: TZModKemBytes32; out ct: TBytes);
var
  tHat, y, e1, u, v, acc, tmp, tmpM: TZModKemPolyVec;
  matT: TZModKemMat;
  rho: TZModKemBytes32;
  prfOut: TZModKemPrfBuf;
  e2, mu, tmpPoly, prod: TZModKemPoly;
  i, j, n, pkLen, c1Len: Integer;
begin
  ct := nil;
  pkLen := 384 * k + 32;
  for i := 0 to k - 1 do
    ZModKemDecode(@pk[i * 384], 12, tHat[i]);
  Move(pk[pkLen - 32], rho[0], 32);

  for i := 0 to k - 1 do
    for j := 0 to k - 1 do
      ZModKemSampleNTT(rho, Byte(i), Byte(j), matT[i][j]);

  n := 0;
  for i := 0 to k - 1 do
  begin
    ZModKemPRF(eta1, r, Byte(n), prfOut);
    Inc(n);
    ZModKemCBD(y[i], @prfOut[0], eta1);
  end;
  for i := 0 to k - 1 do
  begin
    ZModKemPRF(eta2, r, Byte(n), prfOut);
    Inc(n);
    ZModKemCBD(e1[i], @prfOut[0], eta2);
  end;
  ZModKemPRF(eta2, r, Byte(n), prfOut);
  ZModKemCBD(e2, @prfOut[0], eta2);

  for i := 0 to k - 1 do
    ZModKemNTT(y[i]);

  for i := 0 to k - 1 do
  begin
    for j := 0 to 255 do
      acc[i][j] := 0;
    for j := 0 to k - 1 do
    begin
      ZModKemPolyMul(prod, matT[i][j], y[j]);
      ZModKemPolyAdd(acc[i], prod);
    end;
    ZModKemInvNTT(acc[i]);
    ZModKemPolyAdd(acc[i], e1[i]);
    ZModKemCompress(acc[i], du);
  end;

  { v = InvNTT(t_hat^T * y_hat) + e2 + Decompress_1(m) }
  for j := 0 to 255 do
    v[0][j] := 0;
  for i := 0 to k - 1 do
  begin
    ZModKemPolyMul(prod, tHat[i], y[i]);
    ZModKemPolyAdd(v[0], prod);
  end;
  ZModKemInvNTT(v[0]);
  ZModKemPolyAdd(v[0], e2);
  ZModKemDecode(@m[0], 1, tmpPoly);
  ZModKemDecompress(tmpPoly, 1);
  ZModKemPolyAdd(v[0], tmpPoly);
  ZModKemCompress(v[0], dv);

  c1Len := 32 * du * k;
  SetLength(ct, c1Len + 32 * dv);
  FillChar(ct[0], Length(ct), 0);
  for i := 0 to k - 1 do
    ZModKemEncode(acc[i], du, @ct[i * 32 * du]);
  ZModKemEncode(v[0], dv, @ct[c1Len]);
  { Clear stack copies of secret randomness. }
  ZModSecureZero(@y[0], SizeOf(y));
  ZModSecureZero(@prfOut[0], SizeOf(prfOut));
end;

{
 * K-PKE.Decrypt (FIPS 203 Algorithm 15).  Returns the 32-byte message.
 *}
procedure ZModKemKPKEDecrypt(k, du, dv: Integer; const dkPke: TBytes;
  const ct: TBytes; out m: TZModKemBytes32);
var
  u, sHat, uHat: TZModKemPolyVec;
  v, w, prod, acc: TZModKemPoly;
  i, j, c1Len: Integer;
begin
  c1Len := 32 * du * k;
  for i := 0 to k - 1 do
  begin
    ZModKemDecode(@ct[i * 32 * du], du, u[i]);
    ZModKemDecompress(u[i], du);
  end;
  ZModKemDecode(@ct[c1Len], dv, v);
  ZModKemDecompress(v, dv);
  for i := 0 to k - 1 do
    ZModKemDecode(@dkPke[i * 384], 12, sHat[i]);

  for i := 0 to k - 1 do
  begin
    uHat[i] := u[i];
    ZModKemNTT(uHat[i]);
  end;
  for j := 0 to 255 do
    acc[j] := 0;
  for i := 0 to k - 1 do
  begin
    ZModKemPolyMul(prod, sHat[i], uHat[i]);
    ZModKemPolyAdd(acc, prod);
  end;
  ZModKemInvNTT(acc);
  w := v;
  ZModKemPolySub(w, acc);
  ZModKemCompress(w, 1);
  ZModKemEncode(w, 1, @m[0]);
end;

{
 * KeyGen_internal(d, z) (Algorithm 16).
 *}
procedure ZModKemKeyGenInternal(Alg: TCryptoAlgId; const d, z: TZModKemBytes32;
  out pk, sk: TBytes);
var
  k, eta1, eta2, du, dv: Integer;
  gIn: array [0 .. 32] of Byte;
  gOut: TZModKemBytes64;
  rho, sigma: TZModKemBytes32;
  mat: TZModKemMat;
  s, e, tHat, acc: TZModKemPolyVec;
  prfOut: TZModKemPrfBuf;
  prod: TZModKemPoly;
  h: TZModKemBytes32;
  i, j, n, ekLen, pkLen: Integer;
begin
  pk := nil;
  sk := nil;
  if not ZModKemGetParams(Alg, k, eta1, eta2, du, dv) then
    Exit;

  Move(d[0], gIn[0], 32);
  gIn[32] := Byte(k);
  ZModSHA3_Hash(72, 64, $06, @gIn[0], 33, @gOut[0]);
  Move(gOut[0], rho[0], 32);
  Move(gOut[32], sigma[0], 32);
  ZModSecureZero(@gOut, SizeOf(gOut));

  for i := 0 to k - 1 do
    for j := 0 to k - 1 do
      ZModKemSampleNTT(rho, Byte(j), Byte(i), mat[i][j]);

  n := 0;
  for i := 0 to k - 1 do
  begin
    ZModKemPRF(eta1, sigma, Byte(n), prfOut);
    Inc(n);
    ZModKemCBD(s[i], @prfOut[0], eta1);
  end;
  for i := 0 to k - 1 do
  begin
    ZModKemPRF(eta1, sigma, Byte(n), prfOut);
    Inc(n);
    ZModKemCBD(e[i], @prfOut[0], eta1);
  end;

  for i := 0 to k - 1 do
  begin
    ZModKemNTT(s[i]);
    ZModKemNTT(e[i]);
  end;

  for i := 0 to k - 1 do
  begin
    for j := 0 to 255 do
      tHat[i][j] := 0;
    for j := 0 to k - 1 do
    begin
      ZModKemPolyMul(prod, mat[i][j], s[j]);
      ZModKemPolyAdd(tHat[i], prod);
    end;
    ZModKemPolyAdd(tHat[i], e[i]);
  end;

  pkLen := 384 * k + 32;
  ekLen := pkLen;
  SetLength(pk, pkLen);
  FillChar(pk[0], pkLen, 0);
  for i := 0 to k - 1 do
    ZModKemEncode(tHat[i], 12, @pk[i * 384]);
  Move(rho[0], pk[384 * k], 32);

  SetLength(sk, 768 * k + 96);
  FillChar(sk[0], Length(sk), 0);
  for i := 0 to k - 1 do
    ZModKemEncode(s[i], 12, @sk[i * 384]);
  Move(pk[0], sk[384 * k], ekLen);
  ZModKemH(@pk[0], ekLen, h);
  Move(h[0], sk[768 * k + 32], 32);
  Move(z[0], sk[768 * k + 64], 32);

  ZModSecureZero(@s[0], SizeOf(s));
  ZModSecureZero(@sigma[0], SizeOf(sigma));
  ZModSecureZero(@prfOut[0], SizeOf(prfOut));
end;

{
 * Encaps_internal(ek, m) (Algorithm 17).  Returns ciphertext and the
 * 32-byte shared secret K.
 *}
function ZModKemEncapsInternal(Alg: TCryptoAlgId; const pk: TBytes;
  const m: TZModKemBytes32; out ct: TBytes; out ss: TZModKemBytes32): Boolean;
var
  k, eta1, eta2, du, dv: Integer;
  gIn: array [0 .. 63] of Byte;
  gOut: TZModKemBytes64;
  h, r: TZModKemBytes32;
  i: Integer;
begin
  ct := nil;
  FillChar(ss[0], 32, 0);
  Result := False;
  if not ZModKemGetParams(Alg, k, eta1, eta2, du, dv) then
    Exit;
  if not ZModKemCheckPK(k, pk) then
    Exit;
  ZModKemH(@pk[0], Length(pk), h);
  Move(m[0], gIn[0], 32);
  Move(h[0], gIn[32], 32);
  ZModSHA3_Hash(72, 64, $06, @gIn[0], 64, @gOut[0]);
  Move(gOut[0], ss[0], 32);
  Move(gOut[32], r[0], 32);
  ZModKemKPKEEncrypt(k, eta1, eta2, du, dv, pk, m, r, ct);
  ZModSecureZero(@gOut, SizeOf(gOut));
  ZModSecureZero(@r, SizeOf(r));
  Result := Length(ct) = 32 * (du * k + dv);
end;

{
 * Decaps(dk, c) (Algorithm 18) with implicit rejection:
 * if re-encryption does not match the ciphertext, the shared secret is
 * replaced by J(z || c) without reporting an error to the caller.
 *}
function ZModKemDecapsInternal(Alg: TCryptoAlgId; const sk, ct: TBytes;
  out ss: TZModKemBytes32): Boolean;
var
  k, eta1, eta2, du, dv: Integer;
  pkLen, ctLen, i: Integer;
  dkPke, pk: TBytes;
  h, z, mPrime, rPrime, kPrime, hCheck, hsh: TZModKemBytes32;
  gIn: array [0 .. 63] of Byte;
  gOut: TZModKemBytes64;
  jIn: TBytes;
  kBar, cPrime: TBytes;
  ctx: TZModKeccakCtx;
  eq: Boolean;
  mask: Byte;
begin
  FillChar(ss[0], 32, 0);
  Result := False;
  if not ZModKemGetParams(Alg, k, eta1, eta2, du, dv) then
    Exit;
  pkLen := 384 * k + 32;
  ctLen := 32 * (du * k + dv);
  if (Length(sk) <> 768 * k + 96) or (Length(ct) <> ctLen) then
    Exit;

  dkPke := Copy(sk, 0, 384 * k);
  pk := Copy(sk, 384 * k, pkLen);
  Move(sk[768 * k + 32], h[0], 32);
  Move(sk[768 * k + 64], z[0], 32);

  { Decapsulation key hash check: H(ek) must equal the stored hash. }
  ZModKemH(@pk[0], pkLen, hCheck);
  if not ZModConstTimeEq(@h[0], @hCheck[0], 32) then
    Exit;
  if not ZModKemCheckPK(k, pk) then
    Exit;

  ZModKemKPKEDecrypt(k, du, dv, dkPke, ct, mPrime);
  Move(mPrime[0], gIn[0], 32);
  Move(h[0], gIn[32], 32);
  ZModSHA3_Hash(72, 64, $06, @gIn[0], 64, @gOut[0]);
  Move(gOut[0], kPrime[0], 32);
  Move(gOut[32], rPrime[0], 32);

  { K_bar = J(z || c) = SHAKE256(z || c, 32). }
  SetLength(jIn, 32 + ctLen);
  Move(z[0], jIn[0], 32);
  Move(ct[0], jIn[32], ctLen);
  ZModKeccakInit(ctx, 136);
  ZModKeccakAbsorb(ctx, @jIn[0], 32 + ctLen);
  ZModKeccakFinalize(ctx, $1F);
  SetLength(kBar, 32);
  ZModKeccakSqueeze(ctx, @kBar[0], 32);
  ZModSecureZero(@ctx, SizeOf(ctx));

  ZModKemKPKEEncrypt(k, eta1, eta2, du, dv, pk, mPrime, rPrime, cPrime);
  eq := (Length(cPrime) = ctLen) and ZModConstTimeEq(@ct[0], @cPrime[0], ctLen);
  if eq then
    mask := 0
  else
    mask := $FF;
  { Constant-time select between K' (eq) and K_bar (not eq). }
  for i := 0 to 31 do
    ss[i] := Byte((kPrime[i] and (Byte(mask) xor $FF)) or (kBar[i] and Byte(mask)));

  ZModSecureZero(@dkPke[0], Length(dkPke));
  ZModSecureZero(@mPrime[0], SizeOf(mPrime));
  ZModSecureZero(@rPrime[0], SizeOf(rPrime));
  Result := True;
end;

class function TModernCrypto.MLKEM_KeyGen(Alg: TCryptoAlgId; out PK, SK: TBytes): Boolean;
var
  d, z: TZModKemBytes32;
  dT, zT: TBytes;
  k, eta1, eta2, du, dv: Integer;
begin
  PK := nil;
  SK := nil;
  if not ZModKemGetParams(Alg, k, eta1, eta2, du, dv) then
  begin
    Result := False;
    Exit;
  end;
  dT := SecureRandom(32);
  zT := SecureRandom(32);
  Move(dT[0], d[0], 32);
  Move(zT[0], z[0], 32);
  ZModKemKeyGenInternal(Alg, d, z, PK, SK);
  ZModSecureZero(@d[0], 32);
  ZModSecureZero(@z[0], 32);
  Result := (Length(PK) > 0) and (Length(SK) > 0);
end;

class function TModernCrypto.MLKEM_KeyGen_Seed(Alg: TCryptoAlgId; const D, Z: TBytes;
  out PK, SK: TBytes): Boolean;
var
  dSeed, zSeed: TZModKemBytes32;
  k, eta1, eta2, du, dv: Integer;
begin
  PK := nil;
  SK := nil;
  Result := False;
  if not ZModKemGetParams(Alg, k, eta1, eta2, du, dv) then
    Exit;
  if (Length(D) <> 32) or (Length(Z) <> 32) then
    Exit;
  Move(D[0], dSeed[0], 32);
  Move(Z[0], zSeed[0], 32);
  ZModKemKeyGenInternal(Alg, dSeed, zSeed, PK, SK);
  ZModSecureZero(@dSeed[0], 32);
  ZModSecureZero(@zSeed[0], 32);
  Result := (Length(PK) = 384 * k + 32) and (Length(SK) = 768 * k + 96);
end;

class function TModernCrypto.MLKEM_Encaps(Alg: TCryptoAlgId; const PK: TBytes;
  out CT, SS: TBytes): Boolean;
var
  mSeed, ssBuf: TZModKemBytes32;
  mT: TBytes;
  k, eta1, eta2, du, dv: Integer;
begin
  CT := nil;
  SS := nil;
  Result := False;
  if not ZModKemGetParams(Alg, k, eta1, eta2, du, dv) then
    Exit;
  mT := SecureRandom(32);
  Move(mT[0], mSeed[0], 32);
  if not ZModKemEncapsInternal(Alg, PK, mSeed, CT, ssBuf) then
    Exit;
  SetLength(SS, 32);
  Move(ssBuf[0], SS[0], 32);
  ZModSecureZero(@mSeed[0], 32);
  Result := True;
end;

class function TModernCrypto.MLKEM_Encaps_Seed(Alg: TCryptoAlgId; const PK, M: TBytes;
  out CT, SS: TBytes): Boolean;
var
  mSeed, ssBuf: TZModKemBytes32;
begin
  CT := nil;
  SS := nil;
  Result := False;
  if Length(M) <> 32 then
    Exit;
  Move(M[0], mSeed[0], 32);
  if not ZModKemEncapsInternal(Alg, PK, mSeed, CT, ssBuf) then
    Exit;
  SetLength(SS, 32);
  Move(ssBuf[0], SS[0], 32);
  Result := True;
end;

class function TModernCrypto.MLKEM_Decaps(Alg: TCryptoAlgId; const SK, CT: TBytes;
  out SS: TBytes): Boolean;
var
  ssBuf: TZModKemBytes32;
begin
  SS := nil;
  if not ZModKemDecapsInternal(Alg, SK, CT, ssBuf) then
  begin
    Result := False;
    Exit;
  end;
  SetLength(SS, 32);
  Move(ssBuf[0], SS[0], 32);
  Result := True;
end;
