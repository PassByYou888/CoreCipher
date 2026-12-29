{
 * ============================================================================
 * Z.Cipher.imp_ModernKDF.inc
 *
 * Memory-hard password hashing KDFs:
 *   - scrypt (RFC 7914) built on PBKDF2-HMAC-SHA256 and Salsa20/8
 *   - Argon2id v1.3 (RFC 9106) built on BLAKE2b and the 1 KiB compression
 *     function G.  Single-threaded but fully parameter-compatible with the
 *     reference implementation (lanes, passes, memory cost in KiB).
 * ============================================================================
 *}

{ ============================================================================ }
{ Section 1: scrypt (RFC 7914)                                                 }
{ ============================================================================ }

{
 * Salsa20/8 core: 64-byte input block -> 64-byte output block.
 * Four double-rounds (8 rounds total) as required by scrypt.
 *}
procedure ZModSalsa20_8(InBlock, OutBlock: PByte);
var
  x, orig: array [0 .. 15] of DWORD;
  i: Integer;
begin
  for i := 0 to 15 do
  begin
    orig[i] := ZModLoadLE32(InBlock + i * 4);
    x[i] := orig[i];
  end;
  for i := 1 to 4 do
  begin
    { column round }
    x[4] := x[4] xor ZModRol32(x[0] + x[12], 7);
    x[8] := x[8] xor ZModRol32(x[4] + x[0], 9);
    x[12] := x[12] xor ZModRol32(x[8] + x[4], 13);
    x[0] := x[0] xor ZModRol32(x[12] + x[8], 18);

    x[9] := x[9] xor ZModRol32(x[5] + x[1], 7);
    x[13] := x[13] xor ZModRol32(x[9] + x[5], 9);
    x[1] := x[1] xor ZModRol32(x[13] + x[9], 13);
    x[5] := x[5] xor ZModRol32(x[1] + x[13], 18);

    x[14] := x[14] xor ZModRol32(x[10] + x[6], 7);
    x[2] := x[2] xor ZModRol32(x[14] + x[10], 9);
    x[6] := x[6] xor ZModRol32(x[2] + x[14], 13);
    x[10] := x[10] xor ZModRol32(x[6] + x[2], 18);

    x[3] := x[3] xor ZModRol32(x[15] + x[11], 7);
    x[7] := x[7] xor ZModRol32(x[3] + x[15], 9);
    x[11] := x[11] xor ZModRol32(x[7] + x[3], 13);
    x[15] := x[15] xor ZModRol32(x[11] + x[7], 18);

    { row round }
    x[1] := x[1] xor ZModRol32(x[0] + x[3], 7);
    x[2] := x[2] xor ZModRol32(x[1] + x[0], 9);
    x[3] := x[3] xor ZModRol32(x[2] + x[1], 13);
    x[0] := x[0] xor ZModRol32(x[3] + x[2], 18);

    x[6] := x[6] xor ZModRol32(x[5] + x[4], 7);
    x[7] := x[7] xor ZModRol32(x[6] + x[5], 9);
    x[4] := x[4] xor ZModRol32(x[7] + x[6], 13);
    x[5] := x[5] xor ZModRol32(x[4] + x[7], 18);

    x[11] := x[11] xor ZModRol32(x[10] + x[9], 7);
    x[8] := x[8] xor ZModRol32(x[11] + x[10], 9);
    x[9] := x[9] xor ZModRol32(x[8] + x[11], 13);
    x[10] := x[10] xor ZModRol32(x[9] + x[8], 18);

    x[12] := x[12] xor ZModRol32(x[15] + x[14], 7);
    x[13] := x[13] xor ZModRol32(x[12] + x[15], 9);
    x[14] := x[14] xor ZModRol32(x[13] + x[12], 13);
    x[15] := x[15] xor ZModRol32(x[14] + x[13], 18);
  end;
  for i := 0 to 15 do
    ZModStoreLE32(OutBlock + i * 4, x[i] + orig[i]);
end;

{
 * scrypt BlockMix (RFC 7914 section 4): operates on 2*r 64-byte blocks.
 * X starts as the last block; each step mixes X with block i through
 * Salsa20/8.  Even outputs are placed in the first half, odd outputs in
 * the second half.
 *}
procedure ZModScryptBlockMix(InOut: PByte; r: Integer);
var
  x, y: array [0 .. 63] of Byte;
  tmp: TBytes;
  i, j, r2: Integer;
  p: PByte;
begin
  r2 := 2 * r;
  SetLength(tmp, r2 * 64);
  CopyPtr(InOut + (r2 - 1) * 64, @x[0], 64);
  for i := 0 to r2 - 1 do
  begin
    p := InOut + i * 64;
    for j := 0 to 63 do
      x[j] := x[j] xor p[j];
    ZModSalsa20_8(@x[0], @y[0]);
    CopyPtr(@y[0], @x[0], 64);
    { destination block index: even i -> i/2, odd i -> r + i/2 }
    if (i and 1) = 0 then
      CopyPtr(@x[0], @tmp[(i div 2) * 64], 64)
    else
      CopyPtr(@x[0], @tmp[(r + i div 2) * 64], 64);
  end;
  CopyPtr(@tmp[0], InOut, r2 * 64);
  ZModSecureZero(@x[0], SizeOf(x));
end;

{
 * scrypt ROMix: fills V[0..N-1] sequentially and then performs the
 * data-dependent random walks.  Caller supplies scratch buffer V of
 * N * 128 * r bytes; BlockMix runs in place on X.
 *}
procedure ZModScryptROMix(X: PByte; N, r: Integer; V: PByte);
var
  blkBytes, i: Integer;
  j: UInt64;
  idx: Integer;
begin
  blkBytes := 128 * r;
  for i := 0 to N - 1 do
  begin
    CopyPtr(X, V + i * blkBytes, blkBytes);
    ZModScryptBlockMix(X, r);
  end;
  for i := 0 to N - 1 do
  begin
    j := ZModLoadLE64(X + (2 * r - 1) * 64);
    idx := Integer(j and UInt64(N - 1));
    { XOR X with V[idx] }
    for j := 0 to UInt64(blkBytes - 1) do
      X[Integer(j)] := X[Integer(j)] xor V[idx * blkBytes + Integer(j)];
    ZModScryptBlockMix(X, r);
  end;
end;

class function TModernCrypto.Scrypt(const Password, Salt: TBytes; N, r, p, OutLen: Integer): TBytes;
var
  b, x, v: TBytes;
  i, blkBytes, lane: Integer;
  pwdP, saltP: PByte;
begin
  Result := nil;
  if (N < 2) or ((N and (N - 1)) <> 0) then
    Exit;
  if (r < 1) or (p < 1) or (OutLen < 1) then
    Exit;
  { Guard against unreasonable memory allocation requests (> 1 GiB) }
  if (UInt64(N) * UInt64(r) * 128 > UInt64(1024) * 1024 * 1024) then
    Exit;
  blkBytes := 128 * r;
  pwdP := ZModTBytesToPtr(Password);
  saltP := ZModTBytesToPtr(Salt);
  b := ZModPBKDF2_HMAC_SHA256(pwdP, Length(Password), saltP, Length(Salt), 1, p * blkBytes);
  if Length(b) <> p * blkBytes then
    Exit;
  SetLength(v, N * blkBytes);
  SetLength(x, blkBytes);
  for lane := 0 to p - 1 do
  begin
    CopyPtr(@b[lane * blkBytes], @x[0], blkBytes);
    ZModScryptROMix(@x[0], N, r, @v[0]);
    CopyPtr(@x[0], @b[lane * blkBytes], blkBytes);
  end;
  Result := ZModPBKDF2_HMAC_SHA256(pwdP, Length(Password), ZModTBytesToPtr(b), Length(b), 1, OutLen);
  ZModSecureZero(@v[0], Length(v));
  ZModSecureZero(@x[0], Length(x));
  ZModSecureZero(@b[0], Length(b));
end;

{ ============================================================================ }
{ Section 2: Argon2id (RFC 9106)                                               }
{ ============================================================================ }

type
  TZModArgon2Block = array [0 .. 127] of UInt64;
  PZModArgon2Block = ^TZModArgon2Block;

{
 * Argon2 BLAKE2b long hash H'^T(X), RFC 9106 section 3.3.
 *}
function ZModArgon2HPrime(OutLen: Integer; Data: PByte; DataLen: NativeInt): TBytes;
var
  ctx: TZModBlake2bCtx;
  lenBytes: array [0 .. 3] of Byte;
  outBuf, inBuf: array [0 .. 63] of Byte;
  toProduce, i: Integer;
begin
  ZModStoreLE32(@lenBytes[0], DWORD(OutLen));
  if OutLen <= 64 then
  begin
    SetLength(Result, OutLen);
    ZModBlake2bInit(ctx, OutLen, nil, 0);
    ZModBlake2bUpdate(ctx, @lenBytes[0], 4);
    ZModBlake2bUpdate(ctx, Data, DataLen);
    ZModBlake2bFinal(ctx, @Result[0], OutLen);
    Exit;
  end;
  SetLength(Result, OutLen);
  ZModBlake2bInit(ctx, 64, nil, 0);
  ZModBlake2bUpdate(ctx, @lenBytes[0], 4);
  ZModBlake2bUpdate(ctx, Data, DataLen);
  ZModBlake2bFinal(ctx, @outBuf[0], 64);
  CopyPtr(@outBuf[0], @Result[0], 32);
  toProduce := OutLen - 32;
  i := 32;
  while toProduce > 64 do
  begin
    CopyPtr(@outBuf[0], @inBuf[0], 64);
    ZModBlake2bInit(ctx, 64, nil, 0);
    ZModBlake2bUpdate(ctx, @inBuf[0], 64);
    ZModBlake2bFinal(ctx, @outBuf[0], 64);
    CopyPtr(@outBuf[0], @Result[i], 32);
    Inc(i, 32);
    Dec(toProduce, 32);
  end;
  CopyPtr(@outBuf[0], @inBuf[0], 64);
  ZModBlake2bInit(ctx, toProduce, nil, 0);
  ZModBlake2bUpdate(ctx, @inBuf[0], 64);
  ZModBlake2bFinal(ctx, @Result[i], toProduce);
end;

{
 * Argon2's BlaMka G function: a + b + 2*low32(a)*low32(b) with the four
 * fixed rotations (32, 24, 16, 63).
 *}
procedure ZModArgon2G(var a, b, c, d: UInt64); {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  a := a + b + 2 * (UInt64(DWORD(a)) * UInt64(DWORD(b)));
  d := ZModRor64(d xor a, 32);
  c := c + d + 2 * (UInt64(DWORD(c)) * UInt64(DWORD(d)));
  b := ZModRor64(b xor c, 24);
  a := a + b + 2 * (UInt64(DWORD(a)) * UInt64(DWORD(b)));
  d := ZModRor64(d xor a, 16);
  c := c + d + 2 * (UInt64(DWORD(c)) * UInt64(DWORD(d)));
  b := ZModRor64(b xor c, 63);
end;

{
 * One 16-word BLAKE2 round without message input, operating directly on
 * 16 selected words of the 128-word block R.  Indices are passed by an
 * array so the same code serves the column and row passes.
 *}
procedure ZModArgon2Round(var R: TZModArgon2Block; const Idx: array of Integer);
begin
  ZModArgon2G(R[Idx[0]], R[Idx[4]], R[Idx[8]], R[Idx[12]]);
  ZModArgon2G(R[Idx[1]], R[Idx[5]], R[Idx[9]], R[Idx[13]]);
  ZModArgon2G(R[Idx[2]], R[Idx[6]], R[Idx[10]], R[Idx[14]]);
  ZModArgon2G(R[Idx[3]], R[Idx[7]], R[Idx[11]], R[Idx[15]]);
  ZModArgon2G(R[Idx[0]], R[Idx[5]], R[Idx[10]], R[Idx[15]]);
  ZModArgon2G(R[Idx[1]], R[Idx[6]], R[Idx[11]], R[Idx[12]]);
  ZModArgon2G(R[Idx[2]], R[Idx[7]], R[Idx[8]], R[Idx[13]]);
  ZModArgon2G(R[Idx[3]], R[Idx[4]], R[Idx[9]], R[Idx[14]]);
end;

{
 * Argon2 compression function G:
 *   R = Ref XOR Prev (and optionally XOR old Next)
 *   apply 8 column rounds and 8 row rounds of the BlaMka permutation
 *   Next = Tmp XOR R (where Tmp = R, or R XOR old Next when WithXor)
 *}
procedure ZModArgon2FillBlock(Prev, Ref, Next: PZModArgon2Block; WithXor: Boolean);
var
  R, Tmp: TZModArgon2Block;
  i, j: Integer;
  idx: array [0 .. 15] of Integer;
begin
  for i := 0 to 127 do
  begin
    R[i] := Ref^[i] xor Prev^[i];
    if WithXor then
      Tmp[i] := R[i] xor Next^[i]
    else
      Tmp[i] := R[i];
  end;
  { 8 rounds over rows of 16 consecutive words }
  for i := 0 to 7 do
  begin
    for j := 0 to 15 do
      idx[j] := 16 * i + j;
    ZModArgon2Round(R, idx);
  end;
  { 8 rounds over columns of odd/even word pairs }
  for i := 0 to 7 do
  begin
    for j := 0 to 7 do
    begin
      idx[2 * j] := 2 * i + 16 * j;
      idx[2 * j + 1] := 2 * i + 16 * j + 1;
    end;
    ZModArgon2Round(R, idx);
  end;
  for i := 0 to 127 do
    Next^[i] := Tmp[i] xor R[i];
end;

{
 * Generate the next block of 128 pseudo-random addresses for
 * data-independent addressing (Argon2i / Argon2id first half of pass 0).
 *}
procedure ZModArgon2NextAddresses(var AddressBlock, InputBlock, ZeroBlock: TZModArgon2Block);
begin
  Inc(InputBlock[6]);
  ZModArgon2FillBlock(@ZeroBlock, @InputBlock, @AddressBlock, False);
  ZModArgon2FillBlock(@ZeroBlock, @AddressBlock, @AddressBlock, False);
end;

{
 * Map a 32-bit pseudo-random value to a reference block index using
 * RFC 9106 section 3.4.2 (index_alpha).
 *}
function ZModArgon2IndexAlpha(Pass, Slice, Index, RefLane, Lane: Integer;
  PseudoRand: DWORD; SegmentLength, LaneLength: Integer): Integer;
var
  areaSize, startPos, refIndex: Integer;
  rel, sameLane: Boolean;
  rpos: UInt64;
begin
  sameLane := RefLane = Lane;
  if Pass = 0 then
  begin
    if Slice = 0 then
      areaSize := Index - 1
    else if sameLane then
      areaSize := Slice * SegmentLength + Index - 1
    else
    begin
      if Index = 0 then
        areaSize := Slice * SegmentLength - 1
      else
        areaSize := Slice * SegmentLength;
    end;
  end
  else
  begin
    if sameLane then
      areaSize := LaneLength - SegmentLength + Index - 1
    else
    begin
      if Index = 0 then
        areaSize := LaneLength - SegmentLength - 1
      else
        areaSize := LaneLength - SegmentLength;
    end;
  end;
  rpos := UInt64(PseudoRand);
  rpos := (rpos * rpos) shr 32;
  rpos := UInt64(areaSize) - 1 - ((UInt64(areaSize) * rpos) shr 32);
  startPos := 0;
  if Pass <> 0 then
  begin
    if Slice = 3 then
      startPos := 0
    else
      startPos := (Slice + 1) * SegmentLength;
  end;
  refIndex := (startPos + Integer(rpos)) mod LaneLength;
  Result := refIndex;
end;

{
 * Argon2id password hashing (RFC 9106, version 0x13, type 2).
 * Memory is allocated as one flat array of 1 KiB blocks (128 UInt64 each).
 *}
class function TModernCrypto.Argon2id(const Password, Salt: TBytes; TCost, MCostKiB, Parallelism, OutLen: Integer): TBytes;
var
  lanes, mPrime, laneLength, segLength, pass, slice, lane, i, idx, currOff, prevOff, refLane, refIndex, refOff: Integer;
  mem: array of UInt64;
  h0: array [0 .. 71] of Byte;
  seed: array [0 .. 71] of Byte;
  bctx: TZModBlake2bCtx;
  blockBytes: array [0 .. 1023] of Byte;
  tmpBlock: TBytes;
  zeroBlock, inputBlock, addressBlock: TZModArgon2Block;
  blockHash: TZModArgon2Block;
  pwdP, saltP: PByte;
  pseudo, r32, tmp32: UInt64;
  dataIndependent: Boolean;
  startIdx: Integer;
begin
  Result := nil;
  if OutLen < 4 then
    Exit;
  if TCost < 1 then
    Exit;
  if Parallelism < 1 then
    Exit;
  if MCostKiB < 8 * Parallelism then
    Exit;
  if Length(Salt) < 8 then
    Exit;
  lanes := Parallelism;
  mPrime := 4 * lanes * (MCostKiB div (4 * lanes));
  if mPrime < 8 * lanes then
    Exit;
  laneLength := mPrime div lanes;
  segLength := laneLength div 4;

  { H0 = BLAKE2b-64 over all parameters and inputs }
  pwdP := ZModTBytesToPtr(Password);
  saltP := ZModTBytesToPtr(Salt);
  ZModBlake2bInit(bctx, 64, nil, 0);
  ZModStoreLE32(@h0[0], DWORD(lanes));
  ZModStoreLE32(@h0[4], DWORD(OutLen));
  ZModStoreLE32(@h0[8], DWORD(MCostKiB));
  ZModStoreLE32(@h0[12], DWORD(TCost));
  ZModStoreLE32(@h0[16], DWORD($13));
  ZModStoreLE32(@h0[20], DWORD(2));
  ZModStoreLE32(@h0[24], DWORD(Length(Password)));
  ZModBlake2bUpdate(bctx, @h0[0], 28);
  if Length(Password) > 0 then
    ZModBlake2bUpdate(bctx, pwdP, Length(Password));
  ZModStoreLE32(@h0[0], DWORD(Length(Salt)));
  ZModBlake2bUpdate(bctx, @h0[0], 4);
  if Length(Salt) > 0 then
    ZModBlake2bUpdate(bctx, saltP, Length(Salt));
  FillChar(h0[0], 8, 0);
  ZModBlake2bUpdate(bctx, @h0[0], 8); { secret length = 0, associated data length = 0 }
  ZModBlake2bFinal(bctx, @h0[0], 64);
  CopyPtr(@h0[0], @seed[0], 64);

  SetLength(mem, mPrime * 128);
  { First two blocks per lane: H'^1024(H0 || LE32(blockIdx) || LE32(lane)) }
  for lane := 0 to lanes - 1 do
  begin
    for idx := 0 to 1 do
    begin
      ZModStoreLE32(@seed[64], DWORD(idx));
      ZModStoreLE32(@seed[68], DWORD(lane));
      tmpBlock := ZModArgon2HPrime(1024, @seed[0], 72);
      Move(tmpBlock[0], mem[(lane * laneLength + idx) * 128], 1024);
    end;
  end;

  for pass := 0 to TCost - 1 do
  begin
    for slice := 0 to 3 do
    begin
      for lane := 0 to lanes - 1 do
      begin
        dataIndependent := (pass = 0) and (slice < 2);
        if dataIndependent then
        begin
          FillChar(zeroBlock, SizeOf(zeroBlock), 0);
          FillChar(inputBlock, SizeOf(inputBlock), 0);
          inputBlock[0] := UInt64(pass);
          inputBlock[1] := UInt64(lane);
          inputBlock[2] := UInt64(slice);
          inputBlock[3] := UInt64(mPrime);
          inputBlock[4] := UInt64(TCost);
          inputBlock[5] := 2; { Argon2id }
        end;
        startIdx := 0;
        if (pass = 0) and (slice = 0) then
        begin
          startIdx := 2;
          if dataIndependent then
            ZModArgon2NextAddresses(addressBlock, inputBlock, zeroBlock);
        end;
        currOff := lane * laneLength + slice * segLength + startIdx;
        if (currOff mod laneLength) = 0 then
          prevOff := currOff + laneLength - 1
        else
          prevOff := currOff - 1;
        for i := startIdx to segLength - 1 do
        begin
          if (currOff mod laneLength) = 1 then
            prevOff := currOff - 1;
          if dataIndependent then
          begin
            if (i mod 128) = 0 then
              ZModArgon2NextAddresses(addressBlock, inputBlock, zeroBlock);
            pseudo := addressBlock[i mod 128];
          end
          else
            pseudo := mem[prevOff * 128];
          r32 := (pseudo shr 32) mod UInt64(lanes);
          refLane := Integer(r32);
          if (pass = 0) and (slice = 0) then
            refLane := lane;
          tmp32 := pseudo and $FFFFFFFF;
          refIndex := ZModArgon2IndexAlpha(pass, slice, i, refLane, lane, DWORD(tmp32), segLength, laneLength);
          refOff := refLane * laneLength + refIndex;
          ZModArgon2FillBlock(@mem[prevOff * 128], @mem[refOff * 128], @mem[currOff * 128], pass <> 0);
          Inc(currOff);
          Inc(prevOff);
        end;
      end;
    end;
  end;

  { Final block = XOR of the last block of every lane }
  blockHash := PZModArgon2Block(@mem[(laneLength - 1) * 128])^;
  for lane := 1 to lanes - 1 do
  begin
    for i := 0 to 127 do
      blockHash[i] := blockHash[i] xor PZModArgon2Block(@mem[(lane * laneLength + laneLength - 1) * 128])^[i];
  end;
  for i := 0 to 127 do
    ZModStoreLE64(@blockBytes[i * 8], blockHash[i]);
  Result := ZModArgon2HPrime(OutLen, @blockBytes[0], 1024);
  ZModSecureZero(@mem[0], Length(mem) * SizeOf(UInt64));
  ZModSecureZero(@blockBytes[0], SizeOf(blockBytes));
end;