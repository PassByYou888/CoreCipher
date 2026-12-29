{
 * ============================================================================
 * Z.Cipher.imp_ModernBigNum.inc
 *
 * Fixed-width 256-bit unsigned multi-precision arithmetic with Montgomery
 * modular multiplication.  Used by the elliptic-curve modules (X25519,
 * Ed25519 and SM2).  Limbs are 32-bit little-endian: value = sum(limb[i] *
 * 2^(32*i)).  Moduli must be odd and strictly below 2^256.
 * ============================================================================
 *}

type
  TZModBN256 = array [0 .. 7] of DWORD;

  TZModMontCtx = record
    M: TZModBN256;
    R2: TZModBN256; { 2^512 mod M }
    N0Inv: DWORD;   { -M^-1 mod 2^32 }
  end;

function ZModBNZero: TZModBN256;
var
  i: Integer;
begin
  for i := 0 to 7 do
    Result[i] := 0;
end;

function ZModBNFromU64(v: UInt64): TZModBN256;
begin
  Result := ZModBNZero;
  Result[0] := DWORD(v and $FFFFFFFF);
  Result[1] := DWORD(v shr 32);
end;

function ZModBNCmp(const a, b: TZModBN256): Integer;
var
  i: Integer;
begin
  for i := 7 downto 0 do
  begin
    if a[i] < b[i] then
    begin
      Result := -1;
      Exit;
    end;
    if a[i] > b[i] then
    begin
      Result := 1;
      Exit;
    end;
  end;
  Result := 0;
end;

function ZModBNIsZero(const a: TZModBN256): Boolean;
var
  i: Integer;
begin
  for i := 0 to 7 do
    if a[i] <> 0 then
    begin
      Result := False;
      Exit;
    end;
  Result := True;
end;

function ZModBNGetBit(const a: TZModBN256; BitIndex: Integer): Boolean;
begin
  Result := ((a[BitIndex div 32] shr (BitIndex mod 32)) and 1) <> 0;
end;

{
 * Add with carry out (0 or 1).
 *}
function ZModBNAddRaw(const a, b: TZModBN256; out carryOut: DWORD): TZModBN256;
var
  i: Integer;
  s: UInt64;
begin
  carryOut := 0;
  for i := 0 to 7 do
  begin
    s := UInt64(a[i]) + UInt64(b[i]) + UInt64(carryOut);
    Result[i] := DWORD(s and $FFFFFFFF);
    carryOut := DWORD(s shr 32);
  end;
end;

{
 * Subtract with borrow out (0 or 1).  The result is modulo 2^256 when
 * borrow is 1.
 *}
function ZModBNSubRaw(const a, b: TZModBN256; out borrowOut: DWORD): TZModBN256;
var
  i: Integer;
  d: Int64;
  borrow: DWORD;
begin
  borrow := 0;
  for i := 0 to 7 do
  begin
    d := Int64(a[i]) - Int64(b[i]) - Int64(borrow);
    if d < 0 then
    begin
      Result[i] := DWORD(d + (Int64(1) shl 32));
      borrow := 1;
    end
    else
    begin
      Result[i] := DWORD(d);
      borrow := 0;
    end;
  end;
  borrowOut := borrow;
end;

{
 * (a + b) mod M
 *}
function ZModBNAddMod(const M, a, b: TZModBN256): TZModBN256;
var
  carry, borrow: DWORD;
  s: TZModBN256;
begin
  s := ZModBNAddRaw(a, b, carry);
  if (carry <> 0) or (ZModBNCmp(s, M) >= 0) then
    Result := ZModBNSubRaw(s, M, borrow)
  else
    Result := s;
end;

{
 * (a - b) mod M
 *}
function ZModBNSubMod(const M, a, b: TZModBN256): TZModBN256;
var
  borrow, carry: DWORD;
  d: TZModBN256;
begin
  d := ZModBNSubRaw(a, b, borrow);
  if borrow <> 0 then
    Result := ZModBNAddRaw(d, M, carry)
  else
    Result := d;
end;

{
 * (2 * a) mod M, handling moduli whose top bit is set.
 *}
function ZModBNDoubleMod(const M, a: TZModBN256): TZModBN256;
var
  i: Integer;
  carry, nextCarry, borrow: DWORD;
  r: TZModBN256;
begin
  carry := 0;
  for i := 0 to 7 do
  begin
    nextCarry := a[i] shr 31;
    r[i] := (a[i] shl 1) or carry;
    carry := nextCarry;
  end;
  if (carry <> 0) or (ZModBNCmp(r, M) >= 0) then
    Result := ZModBNSubRaw(r, M, borrow)
  else
    Result := r;
end;

{
 * Parse a 64-character big-endian hex string into a 256-bit integer.
 *}
function ZModBNFromHexBE(const Hex: string): TZModBN256;
var
  i, hi, lo, b: Integer;
  bytes: array [0 .. 31] of Byte;

  function H(c: Char): Integer;
  begin
    case c of
      '0'..'9': Result := Ord(c) - Ord('0');
      'A'..'F': Result := Ord(c) - Ord('A') + 10;
      'a'..'f': Result := Ord(c) - Ord('a') + 10;
    else
      Result := 0;
    end;
  end;
begin
  Result := ZModBNZero;
  if Length(Hex) <> 64 then
    Exit;
  for i := 0 to 31 do
  begin
    hi := H(Hex[1 + i * 2]);
    lo := H(Hex[2 + i * 2]);
    bytes[i] := Byte((hi shl 4) or lo);
  end;
  { bytes[31] is the least significant byte }
  for i := 0 to 7 do
  begin
    b := 31 - i * 4;
    Result[i] := DWORD(bytes[b]) or (DWORD(bytes[b - 1]) shl 8) or
      (DWORD(bytes[b - 2]) shl 16) or (DWORD(bytes[b - 3]) shl 24);
  end;
end;

{
 * Load 32 little-endian bytes into a 256-bit integer (no reduction).
 *}
function ZModBNFromBytesLE(p: PByte): TZModBN256;
var
  i: Integer;
begin
  for i := 0 to 7 do
    Result[i] := ZModLoadLE32(p + i * 4);
end;

{
 * Store a 256-bit integer as 32 little-endian bytes.
 *}
procedure ZModBNToBytesLE(const a: TZModBN256; p: PByte);
var
  i: Integer;
begin
  for i := 0 to 7 do
    ZModStoreLE32(p + i * 4, a[i]);
end;

{
 * Load 32 big-endian bytes into a 256-bit integer.
 *}
function ZModBNFromBytesBE(p: PByte): TZModBN256;
var
  i: Integer;
begin
  for i := 0 to 7 do
  begin
    { Big-endian input: p[0] is the most significant byte. Limb i covers
      bytes 28-4i (most significant) down to 31-4i (least significant). }
    Result[i] := DWORD(p[31 - i * 4]) or (DWORD(p[30 - i * 4]) shl 8) or
      (DWORD(p[29 - i * 4]) shl 16) or (DWORD(p[28 - i * 4]) shl 24);
  end;
end;

procedure ZModBNToBytesBE(const a: TZModBN256; p: PByte);
var
  i: Integer;
  v: DWORD;
begin
  for i := 0 to 7 do
  begin
    v := a[7 - i];
    p[i * 4] := Byte(v shr 24);
    p[i * 4 + 1] := Byte(v shr 16);
    p[i * 4 + 2] := Byte(v shr 8);
    p[i * 4 + 3] := Byte(v);
  end;
end;

{
 * Multiplicative inverse of an odd 32-bit integer modulo 2^32 via
 * Newton iteration (each step doubles the number of correct bits).
 *}
function ZModBNInv32(a: DWORD): DWORD;
var
  x, i: DWORD;
begin
  x := a;
  for i := 1 to 5 do
  begin
    x := DWORD(UInt64(x) * UInt64(DWORD(2 - DWORD(UInt64(a) * UInt64(x)))));
  end;
  Result := x;
end;

{
 * Prepare a Montgomery context for an odd modulus M < 2^256.
 * R2 = 2^512 mod M is computed by 512 modular doublings from 1.
 *}
procedure ZModMontInit(var Ctx: TZModMontCtx; const M: TZModBN256);
var
  r: TZModBN256;
  i: Integer;
  inv: DWORD;
begin
  Ctx.M := M;
  inv := ZModBNInv32(M[0]);
  Ctx.N0Inv := DWORD(0 - inv);
  r := ZModBNFromU64(1);
  for i := 1 to 512 do
    r := ZModBNDoubleMod(M, r);
  Ctx.R2 := r;
end;

{
 * Montgomery multiplication: returns A * B * R^-1 mod M, where R = 2^256.
 * Both inputs must already be in Montgomery form (or be normal values
 * used as operands with R2 to convert into Montgomery form).
 *}
function ZModBNMontMul(const Ctx: TZModMontCtx; const A, B: TZModBN256): TZModBN256;
var
  t: array [0 .. 16] of DWORD;
  i, j, k: Integer;
  prod, carry, u: UInt64;
  res: TZModBN256;
  borrow: DWORD;
begin
  FillChar(t, SizeOf(t), 0);
  { 256x256 -> 512-bit schoolbook product }
  for i := 0 to 7 do
  begin
    carry := 0;
    for j := 0 to 7 do
    begin
      prod := UInt64(A[i]) * UInt64(B[j]) + UInt64(t[i + j]) + carry;
      t[i + j] := DWORD(prod and $FFFFFFFF);
      carry := prod shr 32;
    end;
    k := i + 8;
    while carry <> 0 do
    begin
      prod := UInt64(t[k]) + carry;
      t[k] := DWORD(prod and $FFFFFFFF);
      carry := prod shr 32;
      Inc(k);
    end;
  end;
  { Montgomery reduction: for i=0..7, add u*M*2^(32i) to clear limb i }
  for i := 0 to 7 do
  begin
    u := UInt64(DWORD(UInt64(t[i]) * UInt64(Ctx.N0Inv)));
    carry := 0;
    for j := 0 to 7 do
    begin
      prod := UInt64(t[i + j]) + u * UInt64(Ctx.M[j]) + carry;
      t[i + j] := DWORD(prod and $FFFFFFFF);
      carry := prod shr 32;
    end;
    k := i + 8;
    while carry <> 0 do
    begin
      prod := UInt64(t[k]) + carry;
      t[k] := DWORD(prod and $FFFFFFFF);
      carry := prod shr 32;
      Inc(k);
    end;
  end;
  for j := 0 to 7 do
    res[j] := t[j + 8];
  if (t[16] <> 0) or (ZModBNCmp(res, Ctx.M) >= 0) then
    res := ZModBNSubRaw(res, Ctx.M, borrow);
  Result := res;
end;

function ZModBNToMont(const Ctx: TZModMontCtx; const A: TZModBN256): TZModBN256;
begin
  Result := ZModBNMontMul(Ctx, A, Ctx.R2);
end;

function ZModBNFromMont(const Ctx: TZModMontCtx; const A: TZModBN256): TZModBN256;
var
  one: TZModBN256;
begin
  one := ZModBNFromU64(1);
  Result := ZModBNMontMul(Ctx, A, one);
end;

{
 * Modular exponentiation in Montgomery form: returns Base^Exp in Montgomery
 * form.  Base must be in Montgomery form; Exp is a 256-bit normal integer.
 *}
function ZModBNMontPow(const Ctx: TZModMontCtx; const Base, Exp: TZModBN256): TZModBN256;
var
  i: Integer;
begin
  Result := ZModBNToMont(Ctx, ZModBNFromU64(1));
  for i := 255 downto 0 do
  begin
    Result := ZModBNMontMul(Ctx, Result, Result);
    if ZModBNGetBit(Exp, i) then
      Result := ZModBNMontMul(Ctx, Result, Base);
  end;
end;

{
 * Reduce an arbitrarily long little-endian byte string modulo M (normal
 * representation).  Horner's rule with 8 modular doublings per byte.
 *}
function ZModBNReduceLE(const Ctx: TZModMontCtx; Data: PByte; Len: Integer): TZModBN256;
var
  i, b: Integer;
  r, byteVal: TZModBN256;
begin
  r := ZModBNZero;
  for i := Len - 1 downto 0 do
  begin
    for b := 1 to 8 do
      r := ZModBNDoubleMod(Ctx.M, r);
    byteVal := ZModBNFromU64(UInt64(Data[i]));
    r := ZModBNAddMod(Ctx.M, r, byteVal);
  end;
  Result := r;
end;

{
 * Constant-time conditional swap of two 256-bit values (Mask = 0 or 1).
 *}
procedure ZModBNCondSwap(var a, b: TZModBN256; Mask: DWORD);
var
  i: Integer;
  m, t: DWORD;
begin
  m := DWORD(0 - (Mask and 1));
  for i := 0 to 7 do
  begin
    t := m and (a[i] xor b[i]);
    a[i] := a[i] xor t;
    b[i] := b[i] xor t;
  end;
end;